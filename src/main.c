/*
 * Headset sample modified:
 * DMIC -> USB Audio Headset Microphone
 */

#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/audio/dmic.h>
#include <zephyr/usb/usb_device.h>
#include <zephyr/usb/class/usb_audio.h>
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(dmic_usb_headset, LOG_LEVEL_INF);

/* ================= DMIC CONFIG ================= */

#define SAMPLE_RATE        16000
#define SAMPLE_BIT_WIDTH   16
#define CHANNELS           1
#define BYTES_PER_SAMPLE   sizeof(int16_t)
#define READ_TIMEOUT_MS    1000

/* 10 ms block */
#define AUDIO_BLOCK_SIZE \
    (BYTES_PER_SAMPLE * (SAMPLE_RATE / 100) * CHANNELS)

#define AUDIO_BLOCK_COUNT  4

K_MEM_SLAB_DEFINE_STATIC(audio_slab,
                         AUDIO_BLOCK_SIZE,
                         AUDIO_BLOCK_COUNT,
                         4);

/* ================= DEVICES ================= */

static const struct device *const dmic_dev =
        DEVICE_DT_GET(DT_ALIAS(dmic));

static const struct device *const hs_dev =
        DEVICE_DT_GET_ONE(usb_audio_hs);

/* ================= USB AUDIO OPS ================= */

static void feature_update(const struct device *dev,
                           const struct usb_audio_fu_evt *evt)
{
    ARG_UNUSED(dev);
    ARG_UNUSED(evt);
}

static const struct usb_audio_ops ops = {
    .feature_update_cb = feature_update,
};

/* ================= MAIN ================= */

int main(void)
{
    int ret;

    LOG_INF("Starting DMIC -> USB Headset Microphone");

    if (!device_is_ready(dmic_dev)) {
        LOG_ERR("DMIC not ready");
        return 0;
    }

    if (!device_is_ready(hs_dev)) {
        LOG_ERR("USB Headset not ready");
        return 0;
    }

    /* ---------- DMIC CONFIG ---------- */

    struct pcm_stream_cfg stream_cfg = {
        .pcm_width  = SAMPLE_BIT_WIDTH,
        .pcm_rate   = SAMPLE_RATE,
        .block_size = AUDIO_BLOCK_SIZE,
        .mem_slab   = &audio_slab,
    };

    struct dmic_cfg cfg = {
        .io = {
            .min_pdm_clk_freq = 1000000,
            .max_pdm_clk_freq = 3500000,
            .min_pdm_clk_dc   = 40,
            .max_pdm_clk_dc   = 60,
        },
        .streams = &stream_cfg,
        .channel = {
            .req_num_streams = 1,
            .req_num_chan    = CHANNELS,
            .req_chan_map_lo =
                dmic_build_channel_map(0, 0, PDM_CHAN_LEFT),
        },
    };

    ret = dmic_configure(dmic_dev, &cfg);
    if (ret) {
        LOG_ERR("DMIC configure failed");
        return 0;
    }

    /* ---------- USB AUDIO ---------- */

    usb_audio_register(hs_dev, &ops);

    ret = usb_enable(NULL);
    if (ret) {
        LOG_ERR("USB enable failed");
        return 0;
    }

    LOG_INF("USB enabled");

    ret = dmic_trigger(dmic_dev, DMIC_TRIGGER_START);
    if (ret) {
        LOG_ERR("DMIC start failed");
        return 0;
    }

    LOG_INF("Streaming DMIC audio to USB headset mic");

    /* ---------- STREAM LOOP ---------- */

    while (1) {
        void *buffer;
        uint32_t size;

        ret = dmic_read(dmic_dev, 0, &buffer, &size, READ_TIMEOUT_MS);
        if (ret == 0 && size > 0) {
            ret = usb_audio_send(hs_dev, buffer, size);
            if (ret) {
                k_mem_slab_free(&audio_slab, buffer);
            }
        }
    }
}

