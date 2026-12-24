// SPDX-License-Identifier: BSD-2-Clause-Patent
// Host unit tests covering the shared SM8550 platform kits under ASan/UBSan.
#include <cassert>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <vector>

#include "ipc/QcomQrtr.h"
#include "ipc/QcomTftpQrtr.h"
#include "ipc/QcomFastrpcProto.h"
#include "ipc/QcomFastrpcListener.h"

#include "dpu/Sm8550DscPps.h"
#include "dpu/Sm8550DpuObservation.h"
#include "dpu/Sm8550Dpu9Catalog.h"
#include "dpu/Sm8550Dpu9Planes.h"

#include "dp/Sm8550QmpDpTables.h"
#include "dp/Sm8550DpCore.h"

#include "gpu/GpuIfpc.h"
#include "gpu/GpuLlcc.h"
#include "gpu/GpuDcvsPolicy.h"

#include "sensors/QcomQshPb.h"
#include "sensors/QcomQshAls.h"
#include "sensors/QcomAlsHidCore.h"

#include "trustzone/QcomScm.h"
#include "trustzone/QcomTeeWire.h"
#include "trustzone/QcomTeeMsg.h"

#include "pmic/Sm8550SpmiArbiter.h"
#include "pmic/Sm8550PmkRtc.h"
#include "pmic/Sm8550Adc5Gen3.h"

#include "thermal/Sm8550Tsens.h"

#include "bus/GeniI2c.h"
#include "bus/SmmuBypass.h"
#include "bus/AppsSmmuLock.h"
#include "bus/MhiBoot.h"
#include "bus/WifiPcieTables.h"

namespace {

static int test_qrtr_send(void *ctx, const uint8_t *pkt, uint32_t len) {
    auto *sent = static_cast<std::vector<std::vector<uint8_t>> *>(ctx);
    sent->emplace_back(pkt, pkt + len);
    return 0;
}

void test_ipc_kits() {
    std::vector<std::vector<uint8_t>> sent;
    QcomQrtr q{};
    qcom_qrtr_init(&q, 1u, test_qrtr_send, &sent);
    assert(qcom_qrtr_add_service(&q, 42u, 1u, 100u, nullptr, nullptr) == 0);
    qcom_qrtr_start(&q);
    assert(!sent.empty());

    QcomTftpServer tftp{};
    qcom_tftp_init(&tftp, &q, nullptr, nullptr, nullptr, nullptr);
    assert(qcom_tftp_strieq("blksize", "BLKSIZE") == 1);
    assert(qcom_tftp_parse_u32("1468") == 1468u);
    char num[16]{};
    assert(qcom_tftp_fmt_u32(num, 512u) == 3u);
    assert(std::strcmp(num, "512") == 0);
    qcom_tftp_shutdown(&tftp);

    assert(qcom_fastrpc_align_up(17u, 16u) == 32u);
    assert(qcom_fastrpc_iova(0x80001000ull) != 0ull);
    uint8_t page[4096]{};
    QcomFastrpcMsg msg{};
    assert(qcom_fastrpc_build_attach_sns(page, 0x80001000ull, 1u, 0, &msg) == 0);
    uint8_t rsp[16]{};
    uint64_t ctx = 0x1122334455667788ull;
    int32_t rv = -5;
    std::memcpy(rsp, &ctx, 8);
    std::memcpy(rsp + 8, &rv, 4);
    uint64_t out_ctx = 0;
    int32_t out_rv = 0;
    assert(qcom_fastrpc_parse_rsp(rsp, 12u, &out_ctx, &out_rv) == 0);
    assert(out_ctx == ctx && out_rv == rv);

    QcomFastrpcListener flis{};
    qcom_flis_init(&flis, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr);
    assert(qcom_flis_streq("adsp", "adsp") == 1);
    qcom_flis_shutdown(&flis);
}

struct MockDpuRegs {
    uint64_t ns = 1000;
};

static int mock_dpu_read32(void *, unsigned region, size_t offset, uint32_t *out) {
    if (region == ShengDpuMdssRegion && offset == 0) { *out = 0x90000000u; return 0; }
    if (region == ShengDpuMdpRegion && offset == 0) { *out = 0x90000000u; return 0; }
    *out = 0u;
    return 0;
}

static uint64_t mock_dpu_now_ns(void *cookie) {
    auto *m = static_cast<MockDpuRegs *>(cookie);
    m->ns += 100;
    return m->ns;
}

void test_dpu_kits() {
    ShengDscInput in{1u, 1u, 8u, 1u, 13u, 128u, 3048u, 2032u, 1524u, 16u};
    uint8_t pps[128]{};
    assert(sheng_dsc_pps(&in, pps) == 0);
    assert(pps[6] == (2032u >> 8) && pps[7] == (2032u & 0xffu));
    assert(pps[8] == (3048u >> 8) && pps[9] == (3048u & 0xffu));

    ShengDscInput bad = in;
    bad.bits_per_component = 10u;
    assert(sheng_dsc_pps(&bad, pps) == -22);

    MockDpuRegs mock{};
    ShengDpuObservationIo io{&mock, {0x1000u, 0x8f000u}, mock_dpu_read32, mock_dpu_now_ns};
    ShengDpuObservation obs{};
    ShengDpuObservationResult res{};
    assert(ShengDpuObserve(&io, &obs, &res) == ShengDpuObservationComplete);
    assert(obs.mdss_version == 0x90000000u && obs.mdp_version == 0x90000000u);
    assert(res.reads > 0u);

    // DPU 9.0 catalog CTL_LAYER_EXT4 & 2-LM DPU_MIXER_SOURCESPLIT pipe-priority invariant.
    assert(sm8550_dpu9::kCtlLayerExt4 == 0x00b8u);
    assert(sm8550_dpu9::rm::pipePriority(4u) < sm8550_dpu9::rm::pipePriority(0u));
    assert(sm8550_dpu9::rm::pipePriority(0u) < sm8550_dpu9::rm::pipePriority(1u));
    const sm8550_dpu9::PanelTopology shengTopo{3048u, 2032u, 2u};
    bool active[4] = {true, true, false, false};
    sm8550_dpu9::Geometry geom[4]{};
    // Layer 0: scaled video only on right slice (1524..3048) -> claims VIG1.
    // Layer 1: full-screen unscaled overlay (0..3048) -> spans both slices; src_split MUST enforce prio(left) < prio(right).
    geom[0] = {0, 0, 800, 600, 1600, 100, 1200, 900};
    geom[1] = {0, 0, 3048, 2032, 0, 0, 3048, 2032};
    sm8550_dpu9::Video vid[4]{};
    sm8550_dpu9::rm::LayerCaps caps[4] = {{false}, {true}, {false}, {false}};
    sm8550_dpu9::rm::Plan plan{};
    assert(sm8550_dpu9::rm::allocate(shengTopo, active, geom, vid, caps, false, true, plan));
    assert(plan.count == 3u);
    for (unsigned a = 0; a < plan.count; ++a) {
        for (unsigned b = a + 1u; b < plan.count; ++b) {
            if (plan.items[a].stage != plan.items[b].stage ||
                (plan.items[a].slice / 2u) != (plan.items[b].slice / 2u) ||
                plan.items[a].pipe == plan.items[b].pipe) continue;
            const unsigned left = plan.items[a].ox0 <= plan.items[b].ox0 ? a : b;
            const unsigned right = left == a ? b : a;
            assert(sm8550_dpu9::rm::pipePriority(plan.items[left].pipe) <
                   sm8550_dpu9::rm::pipePriority(plan.items[right].pipe));
        }
    }
    // 1-LM topology (fuxi) remains unaffected.
    const sm8550_dpu9::PanelTopology fuxiTopo{1080u, 2400u, 1u};
    bool fAct[4] = {true, true, true, true};
    sm8550_dpu9::Geometry fGeom[4] = {
        {0, 0, 1080, 2400, 0, 0, 1080, 2400},
        {0, 0, 64, 64, 100, 100, 64, 64},
        {0, 0, 1080, 200, 0, 2200, 1080, 200},
        {0, 0, 400, 300, 0, 500, 800, 600},
    };
    sm8550_dpu9::rm::LayerCaps fCaps[4] = {{true}, {true}, {true}, {false}};
    assert(sm8550_dpu9::rm::allocate(fuxiTopo, fAct, fGeom, vid, fCaps, true, true, plan));
    assert(plan.count == 4u);
}

void test_dp_kits() {
    assert(sizeof(kShengQmpV6DpSerdes) / sizeof(kShengQmpV6DpSerdes[0]) == 20u);
    assert(sizeof(kShengQmpV6DpTx) / sizeof(kShengQmpV6DpTx[0]) == 11u);
    assert(kShengDpSwingHbrRbr[0][0] == 0x28u);
    assert(kShengDpPreHbr23[0][0] == 0x20u);

    uint8_t pkt[SHENG_DP_ALTMODE_REQ_BYTES]{};
    assert(sheng_dp_altmode_encode_pan_en(pkt) == SHENG_DP_ALTMODE_REQ_BYTES);
    assert(sheng_dp_le32(pkt) == SHENG_DP_ALTMODE_OWNER);
    assert(sheng_dp_le32(pkt + 8) == SHENG_DP_ALTMODE_OP_WRITE_REQ);
    assert(sheng_dp_le32(pkt + 12) == SHENG_DP_ALTMODE_CMD_PAN_EN);

    assert(sheng_dp_altmode_encode_pan_ack(pkt, 0u) == SHENG_DP_ALTMODE_REQ_BYTES);
    assert(sheng_dp_le32(pkt + 8) == SHENG_DP_ALTMODE_OP_WRITE_REQ);
    assert(sheng_dp_le32(pkt + 12) == SHENG_DP_ALTMODE_CMD_PAN_ACK);

    assert(sheng_dp_bw_code_to_khz(0x14u) == 540000u);
    assert(sheng_dp_khz_to_bw_code(810000u) == 0x1eu);
    assert(sheng_dp_max_pclk_for_link(540000u, 4u) > 500000u);
}

static int mock_gpu_read(void *, uint32_t reg, uint32_t *val) {
    *val = reg ^ 0x55aa0000u;
    return 0;
}

static int mock_gpu_write(void *, uint32_t, uint32_t) {
    return 0;
}

void test_gpu_kits() {
    uint8_t pwrup[SHENG_A740_PWRUP_TOTAL_BYTES]{};
    size_t written = 0;
    assert(sheng_gpu_ifpc_build_pwrup(mock_gpu_read, mock_gpu_write, nullptr, pwrup, sizeof(pwrup), &written) == 0);
    assert(written == SHENG_A740_PWRUP_TOTAL_BYTES);

    assert(sheng_gpu_llcc_version_supported(SHENG_LLCC_VERSION_MIN, SHENG_LLCC_BANKS));
    assert(!sheng_gpu_llcc_version_supported(SHENG_LLCC_VERSION_MAX_EXCL, SHENG_LLCC_BANKS));
    assert(sheng_gpu_llcc_gbif_route0(SHENG_LLCC_SLICE_GPU) != 0u);
    assert(sheng_gpu_llcc_gbif_route1(SHENG_LLCC_SLICE_GPUHTW) != 0u);

    assert(sheng_gpu_level_for(220u) == 1u);
    assert(sheng_gpu_level_for(680u) == SHENG_GPU_TOP);
    ShengGpuDcvsConfig cfg = sheng_gpu_dcvs_make_config(3u, 6u, 400u, true, 95u, 5u);
    ShengGpuDcvsState st{};
    ShengGpuDcvsInput in{};
    in.cur = 3u;
    in.active = true;
    in.busy_active = true;
    in.need_mhz = 600u;
    in.peak_mhz = 680u;
    in.gpu_mc = 55000;
    ShengGpuDcvsDecision dec = sheng_gpu_dcvs_decide(&cfg, &in, &st);
    assert(dec.want >= 6u && dec.want <= SHENG_GPU_TOP);
}

void test_sensors_kits() {
    uint8_t buf[32]{};
    qshpb_writer w{};
    qshpb_writer_init(&w, buf, sizeof(buf));
    assert(qshpb_write_varint(&w, (1u << 3) | QSHPB_WT_VARINT) == QSHPB_OK);
    assert(qshpb_write_varint(&w, 123456u) == QSHPB_OK);

    qshpb_reader r{};
    qshpb_reader_init(&r, buf, w.pos);
    uint32_t field = 0, wire = 0;
    uint64_t val = 0;
    assert(qshpb_next_field(&r, &field, &wire) == QSHPB_OK);
    assert(field == 1u && wire == QSHPB_WT_VARINT);
    assert(qshpb_get_uint64(&r, wire, &val) == QSHPB_OK && val == 123456u);

    uint32_t mlux = 0;
    assert(qsh_f32_bits_to_millilux(0x42c80000u, &mlux) == 1); /* 100.0f lux */
    assert(mlux == 100000u);
    assert(qsh_f32_bits_to_millilux(0x7fc00000u, &mlux) == 0); /* NaN */
    assert(qsh_f32_bits_to_millilux(0xbf800000u, &mlux) == 0); /* -1.0f */

    ShengAlsController ctrl{};
    sheng_als_ctrl_init(&ctrl);
    int32_t nits_q16 = 0;
    assert(sheng_als_ctrl_sample(&ctrl, 150000u, 1000u, &nits_q16) == 1);
    assert(nits_q16 > 0);

    assert(sheng_als_mlux_to_lux(103499u) == 103u);
    assert(sheng_als_mlux_to_lux(103500u) == 104u);
    ShengAlsHidFilter hf{};
    sheng_als_hid_filter_init(&hf, 0u);
    assert(sheng_als_hid_filter_accept(&hf, 100u, 1000u) == 1);
    assert(sheng_als_hid_filter_accept(&hf, 100u, 1050u) == 0);
    assert(sheng_als_hid_filter_accept(&hf, 101u, 1050u) == 1);
    char uuid[37]{};
    sheng_als_format_container_uuid(0x123456789abcdef0ull, uuid);
    assert(std::strlen(uuid) == 36u && uuid[8] == '-' && uuid[13] == '-' && uuid[14] == '5');
}

void test_trustzone_kits() {
    assert(qcom_scm_fn(0x02u, 0x05u) != 0u);
    assert(qcom_scm_args(2u, 0u, 1u, 0u) != 0u);
    assert(qcom_scm_args4(4u, 0u, 1u, 2u, 0u) != 0u);
    assert(qcom_ipcc_id(3u, 1u) == ((3u << 16) | 1u));

    uint8_t cdb[12]{};
    qtee_build_rpmb_cdb(cdb, 0xb5u, 512u);
    assert(cdb[0] == 0xb5u && cdb[1] == 0xecu && cdb[3] == 0x01u && cdb[8] == 0x02u);

    uint8_t in_buf[256]{};
    uint8_t payload[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    struct qtee_arg args[1]{};
    args[0].type = QteeIB;
    args[0].buf = payload;
    args[0].size = sizeof(payload);
    assert(qtee_build_invoke(in_buf, sizeof(in_buf), 0x10u, 0x20u, args, 1u) == 0);
}

void test_pmic_and_thermal_kits() {
    std::vector<uint32_t> core(0x3000u / 4u, 0u);
    std::vector<uint32_t> cnfg(0x4000u / 4u, 0u);
    std::vector<uint32_t> obs(0x20000u / 4u, 0u);

    core[0] = BR_VERSION_V7_MIN;
    core[BR_FEATURES / 4u] = 4u;
    core[(BR_APID_MAP + 4u * 1u) / 4u] = (BR_SDAM_PPID << 8) | 1u;
    cnfg[(BR_CNFG_OWNER + 4u * 1u) / 4u] = 0u;
    core[(BR_APID_MAP + 4u * 2u) / 4u] = (BC_RTC_PPID << 8) | 1u;
    cnfg[(BR_CNFG_OWNER + 4u * 2u) / 4u] = 0u;

    struct br_arbiter arb{core.data(), cnfg.data(), 0u};
    struct br_found f{};
    assert(br_find(&arb, &f) == 0 && f.apid == 1 && f.owner == 0);

    int rtc_owner = -1;
    assert(bc_find(&arb, f.apids, BC_RTC_PPID, &rtc_owner) == 2 && rtc_owner == 0);

    obs[(BR_OBS_APID_STRIDE * 1u + BR_STATUS) / 4u] = BR_STATUS_DONE;
    obs[(BR_OBS_APID_STRIDE * 1u + BR_RDATA0) / 4u] = 0x05u;
    uint8_t val = 0;
    assert(br_read8(obs.data(), &arb, 1, BR_REBOOT_CELL, &val) == 0 && val == 0x05u);

    int32_t temp_mc = 0;
    assert(sheng_adc5_code_to_temp_mc(8192u, &temp_mc) == 0);
    assert(temp_mc > 20000 && temp_mc < 30000);

    assert(thermal_tm_base[0] == 0x0c271000ull);
    assert(thermal_tm_base[1] == 0x0c272000ull);
    assert(thermal_tm_base[2] == 0x0c273000ull);
    assert(thermal_srot_base[0] == 0x0c222000ull);
}

struct MockSmmu {
    uint32_t regs[0x40000u / 4u]{};
};

static uint32_t mock_smmu_rd(void *ctx, unsigned off) {
    auto *m = static_cast<MockSmmu *>(ctx);
    return m->regs[off / 4u];
}

static void mock_smmu_wr(void *ctx, unsigned off, uint32_t val) {
    auto *m = static_cast<MockSmmu *>(ctx);
    m->regs[off / 4u] = val;
}

static int g_smmu_locks = 0;
extern "C" bool sm8550_apps_smmu_lock(void) {
    ++g_smmu_locks;
    return true;
}
extern "C" void sm8550_apps_smmu_unlock(void) {
    --g_smmu_locks;
}

void test_bus_kits() {
    auto *smmu = new MockSmmu{};
    smmu->regs[0x20u / 4u] = (1u << 30) | 16u;               /* S1TS + 16 stream match groups */
    smmu->regs[0x24u / 4u] = (3u << 28) | 8u;                /* 16 pages (2^(3+1)), 8 context banks */
    smmu->regs[0x28u / 4u] = (1u << 12) | 0x222u;            /* PTFS_A64 + 40-bit IAS/OAS/UBS */
    struct smmu_io sio{smmu, mock_smmu_rd, mock_smmu_wr};
    struct smmu_plan plan = smmu_plan_bypass(&sio, 0x0400u, 0x80000000ull, 0x10000ull);
    assert(plan.error == nullptr && plan.slot == 0u && plan.bank == 7u);
    assert(smmu_configure_bypass(&sio, &plan, 0x0400u) == nullptr);
    delete smmu;

    {
        AppsSmmuLock lock;
        assert(lock.ready() && g_smmu_locks == 1);
    }
    assert(g_smmu_locks == 0);

    GeniI2c i2c{};
    assert(!geni_i2c_busy(&i2c));

    MhiBhieEntry tbl[4]{};
    const uint64_t addrs[4] = {0x90000000ull, 0x90010000ull, 0x90020000ull, 0x90030000ull};
    uint32_t used = mhi_bhie_table(tbl, 4u, addrs, 0x28000u, 0x10000u);
    assert(used == 3u);
    assert(tbl[0].size == 0x10000u && tbl[2].size == 0x8000u);

    assert(sizeof(wifi_phy::kSerdes) / sizeof(wifi_phy::kSerdes[0]) == 38u);
    assert(sizeof(wifi_phy::kRx) / sizeof(wifi_phy::kRx[0]) == 25u);
}

}  // namespace

int main() {
    test_ipc_kits();
    test_dpu_kits();
    test_dp_kits();
    test_gpu_kits();
    test_sensors_kits();
    test_trustzone_kits();
    test_pmic_and_thermal_kits();
    test_bus_kits();
    std::printf("PASS Sm8550Platform host kit tests (9 kits / 31 files)\n");
    return 0;
}
