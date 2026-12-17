/* SPDX-License-Identifier: BSD-2-Clause-Patent */
/* Parameterized SM8550 AudioReach / APM GPR packet builder and parser.
 * Supports both I2S speaker sinks (e.g., sheng 6xCS35L43) and MI2S/TDM sinks
 * (e.g., xigua TFA9874) plus Codec DMA capture through a shared APM engine. */
#ifndef SM8550_AUDIOREACH_H
#define SM8550_AUDIOREACH_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define AR_APM_IID 1u
#define AR_OP_GRAPH_OPEN 0x01001000u
#define AR_OP_GRAPH_PREPARE 0x01001001u
#define AR_OP_GRAPH_START 0x01001002u
#define AR_OP_GRAPH_STOP 0x01001003u
#define AR_OP_GRAPH_CLOSE 0x01001004u
#define AR_OP_SET_CFG 0x01001006u
#define AR_OP_MEM_MAP 0x03001002u
#define AR_OP_MEM_MAP_DONE 0x03001003u
#define AR_OP_MEM_UNMAP 0x03001004u
#define AR_OP_WRITE 0x04001000u
#define AR_OP_WRITE_DONE 0x05001000u
#define AR_OP_READ 0x04001002u
#define AR_OP_READ_DONE 0x05001002u
#define AR_OP_EOS_RENDERED 0x05001001u

/* Module IDs */
#define AR_MOD_WR_SHMEM 0x07001000u
#define AR_MOD_RD_SHMEM 0x07001001u
#define AR_MOD_PCM_CNV 0x07001003u
#define AR_MOD_PCM_ENC 0x07001004u
#define AR_MOD_PCM_DEC 0x07001005u
#define AR_MOD_I2S_SINK 0x0700100Au
#define AR_MOD_TDM_SINK 0x0700101Au
#define AR_MOD_CODEC_DMA_SOURCE 0x07001024u

/* Default subgraph and module instance IDs */
#define AR_SG_PLAY 0x4001u
#define AR_SG_SPEAKER 0x4005u
#define AR_SG_CAPTURE 0x4003u
#define AR_SG_MIC 0x4007u
#define AR_IID_PLAY_SHMEM 0x6001u
#define AR_IID_PLAY_DEC 0x6002u
#define AR_IID_PLAY_CNV 0x6003u
#define AR_IID_SPEAKER_I2S 0x6051u
#define AR_IID_MIC_DMA 0x6070u
#define AR_IID_CAP_CNV 0x6022u
#define AR_IID_CAP_ENC 0x6023u
#define AR_IID_CAP_SHMEM 0x6024u

/* LPAIF types & interface indices */
#define AR_LPAIF_DEFAULT 0u
#define AR_LPAIF_RXTX 1u
#define AR_LPAIF_WSA 2u
#define AR_LPAIF_VA 3u
#define AR_LPAIF_AXI 4u
#define AR_I2S_PRIMARY 0u
#define AR_I2S_SECONDARY 1u
#define AR_I2S_TERTIARY 2u
#define AR_I2S_QUATERNARY 3u
#define AR_I2S_SD0 1u
#define AR_I2S_SD1 2u
#define AR_I2S_WS_INTERNAL 1u
#define AR_CODEC_TX3 4u

typedef struct {
    uint32_t rate;           /* Hz */
    uint16_t bits;           /* 16 or 24 */
    uint16_t channels;       /* 1..8 */
} ArFormat;

/* Parameterized speaker endpoint configuration for I2S (sheng) or TDM (xigua). */
typedef struct {
    uint32_t lpaif_type;     /* AR_LPAIF_* */
    uint32_t intf_idx;       /* AR_I2S_* or TDM interface index */
    uint16_t sd_line_idx;    /* I2S SD line mask (e.g. AR_I2S_SD1) */
    uint16_t ws_src;         /* AR_I2S_WS_INTERNAL (1) or external (0) */
    uint8_t  is_tdm;         /* 0 = I2S sink, 1 = TDM sink */
    uint8_t  tdm_sync_mode;  /* 0 = short sync, 1 = long sync */
    uint8_t  tdm_sync_src;   /* 1 = internal, 0 = external */
    uint8_t  tdm_invert_sync;
    uint16_t tdm_slot_width; /* bits per TDM slot (e.g. 16 or 32) */
    uint16_t tdm_nslots;     /* slots per frame (e.g. 2, 4, 8) */
    uint32_t tdm_slot_mask;  /* active slot bitmask */
} ArSpeakerEndpoint;

typedef struct {
    uint32_t lpaif_type;     /* e.g. AR_LPAIF_RXTX */
    uint32_t intf_idx;       /* e.g. AR_CODEC_TX3 */
    uint32_t channel_mask;   /* active codec DMA channels */
} ArMicEndpoint;

/* Default sheng-compatible wrappers */
uint32_t ar_open_speaker_device(uint8_t *out, uint32_t capacity, uint32_t port, uint32_t token);
uint32_t ar_config_speaker_device(uint8_t *out, uint32_t capacity, uint32_t port, uint32_t token, const ArFormat *f);
uint32_t ar_open_playback_stream(uint8_t *out, uint32_t capacity, uint32_t port, uint32_t token);
uint32_t ar_config_playback_stream(uint8_t *out, uint32_t capacity, uint32_t port, uint32_t token, const ArFormat *f);
uint32_t ar_config_playback_shmem(uint8_t *out, uint32_t capacity, uint32_t port, uint32_t token, const ArFormat *f);
uint32_t ar_open_mic_device(uint8_t *out, uint32_t capacity, uint32_t port, uint32_t token);
uint32_t ar_config_mic_device(uint8_t *out, uint32_t capacity, uint32_t port, uint32_t token, const ArFormat *f, uint32_t channel_mask);
uint32_t ar_open_capture_stream(uint8_t *out, uint32_t capacity, uint32_t port, uint32_t token);
uint32_t ar_config_capture_stream(uint8_t *out, uint32_t capacity, uint32_t port, uint32_t token, const ArFormat *f);

/* Parameterized builders for board-specific I2S/TDM speaker and Codec DMA mic topologies */
uint32_t ar_open_speaker_device_ex(uint8_t *out, uint32_t capacity, uint32_t port, uint32_t token, const ArSpeakerEndpoint *ep);
uint32_t ar_config_speaker_device_ex(uint8_t *out, uint32_t capacity, uint32_t port, uint32_t token,
                                     const ArFormat *f, const ArSpeakerEndpoint *ep);
uint32_t ar_config_mic_device_ex(uint8_t *out, uint32_t capacity, uint32_t port, uint32_t token,
                                 const ArFormat *f, const ArMicEndpoint *ep);

uint32_t ar_graph_command(uint8_t *out, uint32_t capacity, uint32_t port, uint32_t token, uint32_t opcode, uint32_t sg);
uint32_t ar_map(uint8_t *out, uint32_t capacity, uint32_t port, uint32_t token, uint64_t address, uint32_t bytes);
uint32_t ar_unmap(uint8_t *out, uint32_t capacity, uint32_t port, uint32_t token, uint32_t handle);
uint32_t ar_write(uint8_t *out, uint32_t capacity, uint32_t port, uint32_t token, uint64_t address, uint32_t handle, uint32_t bytes);
uint32_t ar_read(uint8_t *out, uint32_t capacity, uint32_t port, uint32_t token, uint64_t address, uint32_t handle, uint32_t bytes);

#define AR_PRM_IID 2u
#define AR_OP_PRM_REQUEST 0x0100100Fu
#define AR_OP_PRM_RELEASE 0x01001010u
#define AR_OP_PRM_REQUEST_DONE 0x02001002u
#define AR_OP_PRM_RELEASE_DONE 0x02001003u
#define AR_CLK_TX_CORE_MCLK 0x30cu
#define AR_CLK_VA_CORE_MCLK 0x307u
#define AR_HW_MACRO 1u
#define AR_HW_DCODEC 2u
uint32_t ar_prm_clock(uint8_t *out, uint32_t capacity, uint32_t port, uint32_t token, uint32_t clock_id, uint32_t hz);
uint32_t ar_prm_clock_attr(uint8_t *out, uint32_t capacity, uint32_t port, uint32_t token, uint32_t clock_id, uint32_t hz, uint32_t attribute);
uint32_t ar_prm_vote(uint8_t *out, uint32_t capacity, uint32_t port, uint32_t token, uint32_t block, int enable);

typedef struct {
    uint32_t opcode, token, src_port;
    uint32_t result_opcode, status;
    uint32_t handle;
    uint64_t address;
    uint32_t data_bytes, offset;
} ArAnswer;
enum {ArUnknown = 0, ArBasicResult = 1, ArMapped = 2, ArWriteDone = 3, ArReadDone = 4, ArFrameworkState = 5, ArPrmDone = 6, ArBad = -1};
int ar_parse(const uint8_t *in, uint32_t length, ArAnswer *a);

#ifdef __cplusplus
}
#endif

#endif /* SM8550_AUDIOREACH_H */
