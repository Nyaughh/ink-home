/* Ink OS on ESP32-S3. There is no Linux here: the chip has no MMU, so the
 * same shell runs directly on FreeRTOS with an SPI e-paper panel, buttons,
 * and FAT storage on an SD card or the internal flash.
 *
 * Power: the CPU light-sleeps while waiting for a button, and the shell's
 * sleep puts the chip in deep sleep. A button press restarts it, and the shell
 * resumes on the page that was open. */
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/rtc_io.h"
#include "driver/sdmmc_host.h"
#include "driver/spi_master.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_log.h"
#include "esp_sleep.h"
#include "esp_timer.h"
#include "esp_vfs_fat.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdmmc_cmd.h"

#include "ink/data.h"
#include "ink/shell.h"
#include "ink_epd.h"

static const char *TAG = "inkos";

#define HOLD_MS 600
#define DEBOUNCE_MS 25

/* ---- panel bus ---- */

static spi_device_handle_t spi;

static void spi_send(const uint8_t *d, size_t n) {
    while (n) {
        size_t chunk = n > 4000 ? 4000 : n;
        spi_transaction_t t = { .length = chunk * 8, .tx_buffer = d };
        spi_device_polling_transmit(spi, &t);
        d += chunk;
        n -= chunk;
    }
}

static void bus_command(ink_epd_bus *b, uint8_t c) { gpio_set_level(CONFIG_INK_PIN_EPD_DC, 0); spi_send(&c, 1); }
static void bus_data(ink_epd_bus *b, const uint8_t *d, size_t n) { gpio_set_level(CONFIG_INK_PIN_EPD_DC, 1); spi_send(d, n); }
static void bus_reset(ink_epd_bus *b, bool asserted) { gpio_set_level(CONFIG_INK_PIN_EPD_RST, !asserted); }
static bool bus_busy(ink_epd_bus *b) { return gpio_get_level(CONFIG_INK_PIN_EPD_BUSY) != 0; }
static void bus_delay(ink_epd_bus *b, int ms) { vTaskDelay(pdMS_TO_TICKS(ms) ? pdMS_TO_TICKS(ms) : 1); }
#if CONFIG_INK_PIN_EPD_POWER >= 0
static void bus_power(ink_epd_bus *b, bool on) {
#ifdef CONFIG_INK_EPD_POWER_ACTIVE_LOW
    gpio_set_level(CONFIG_INK_PIN_EPD_POWER, !on);
#else
    gpio_set_level(CONFIG_INK_PIN_EPD_POWER, on);
#endif
}
#endif

static void output_pin(int pin, int level) {
    gpio_config_t cfg = { .pin_bit_mask = 1ULL << pin, .mode = GPIO_MODE_OUTPUT };
    gpio_config(&cfg);
    gpio_set_level(pin, level);
}

static ink_epd epd;
static ink_epd_bus bus = { .command = bus_command, .data = bus_data, .reset = bus_reset, .busy = bus_busy,
                           .delay_ms = bus_delay };

static bool panel_open(void) {
    const ink_epd_panel *panel = ink_epd_find(CONFIG_INK_EPD_PANEL);
    if (!panel) { ESP_LOGE(TAG, "unknown panel %s", CONFIG_INK_EPD_PANEL); return false; }
    output_pin(CONFIG_INK_PIN_EPD_DC, 1);
    output_pin(CONFIG_INK_PIN_EPD_RST, 1);
    gpio_config_t in = { .pin_bit_mask = 1ULL << CONFIG_INK_PIN_EPD_BUSY, .mode = GPIO_MODE_INPUT };
    gpio_config(&in);
#if CONFIG_INK_PIN_EPD_POWER >= 0
    output_pin(CONFIG_INK_PIN_EPD_POWER, 0);
    bus.power = bus_power;
    bus_power(&bus, false);
#endif
    spi_bus_config_t buscfg = { .mosi_io_num = CONFIG_INK_PIN_EPD_MOSI, .miso_io_num = -1,
                                .sclk_io_num = CONFIG_INK_PIN_EPD_SCK, .quadwp_io_num = -1, .quadhd_io_num = -1 };
    spi_device_interface_config_t dev = { .clock_speed_hz = CONFIG_INK_EPD_SPI_HZ, .mode = 0,
                                          .spics_io_num = CONFIG_INK_PIN_EPD_CS, .queue_size = 1 };
    if (spi_bus_initialize(SPI2_HOST, &buscfg, SPI_DMA_CH_AUTO) != ESP_OK ||
        spi_bus_add_device(SPI2_HOST, &dev, &spi) != ESP_OK) return false;
    ink_epd_init(&epd, panel, &bus, (ink_rot)(CONFIG_INK_ROTATION / 90 & 3));
    return true;
}

/* ---- buttons ---- */

static const int8_t button_pins[3] = { CONFIG_INK_PIN_BTN_NEXT, CONFIG_INK_PIN_BTN_PREV, CONFIG_INK_PIN_BTN_SELECT };

static void buttons_open(void) {
    for (int i = 0; i < 3; i++) {
        if (button_pins[i] < 0) continue;
        gpio_config_t cfg = { .pin_bit_mask = 1ULL << button_pins[i], .mode = GPIO_MODE_INPUT, .pull_up_en = GPIO_PULLUP_ENABLE };
        gpio_config(&cfg);
    }
}

static int pressed(void) {
    for (int i = 0; i < 3; i++)
        if (button_pins[i] >= 0 && !gpio_get_level(button_pins[i])) return i;
    return -1;
}

static int64_t now_ms(ink_platform *p) {
    /* esp_timer stops in light sleep but is corrected on wake. */
    return esp_timer_get_time() / 1000;
}

static bool wait_event(ink_platform *p, ink_event *ev, int timeout_ms) {
    int64_t deadline = timeout_ms < 0 ? -1 : now_ms(p) + timeout_ms;
    for (;;) {
        int b = pressed();
        if (b >= 0) {
            vTaskDelay(pdMS_TO_TICKS(DEBOUNCE_MS));
            if (pressed() != b) continue;
            int64_t down = now_ms(p);
            bool held = false;
            while (pressed() == b) {
                if (now_ms(p) - down >= HOLD_MS) { held = true; break; }
                vTaskDelay(pdMS_TO_TICKS(10));
            }
            bool only_one = button_pins[1] < 0 && button_pins[2] < 0;
            *ev = (ink_event){ .type = INK_EV_KEY };
            if (b == 0) {
                /* One button does everything: press to move on, hold to choose. */
                ev->key = held ? (only_one ? INK_KEY_SELECT : INK_KEY_PAGE_NEXT) : INK_KEY_DOWN;
            } else if (b == 1) {
                ev->key = held ? INK_KEY_PAGE_PREV : INK_KEY_UP;
            } else {
                ev->key = INK_KEY_SELECT;
                ev->held = held;
            }
            while (pressed() >= 0) vTaskDelay(pdMS_TO_TICKS(10)); /* one event per press */
            return true;
        }
        int64_t left = deadline < 0 ? 3600000 : deadline - now_ms(p);
        if (left <= 0) return false;
#ifdef CONFIG_INK_LIGHT_SLEEP
        for (int i = 0; i < 3; i++)
            if (button_pins[i] >= 0) gpio_wakeup_enable(button_pins[i], GPIO_INTR_LOW_LEVEL);
        esp_sleep_enable_gpio_wakeup();
        esp_sleep_enable_timer_wakeup((uint64_t)left * 1000);
        esp_light_sleep_start();
        esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_TIMER);
#else
        vTaskDelay(pdMS_TO_TICKS(left > 20 ? 20 : left));
#endif
    }
}

static void suspend(ink_platform *p) {
    uint64_t mask = 0;
    for (int i = 0; i < 3; i++) {
        if (button_pins[i] < 0 || !rtc_gpio_is_valid_gpio(button_pins[i])) continue;
        mask |= 1ULL << button_pins[i];
        rtc_gpio_pullup_en(button_pins[i]);
        rtc_gpio_pulldown_dis(button_pins[i]);
    }
    while (pressed() >= 0) vTaskDelay(pdMS_TO_TICKS(10));
    if (!mask) return; /* nothing could wake the chip: stay up and wait */
    esp_sleep_enable_ext1_wakeup(mask, ESP_EXT1_WAKEUP_ANY_LOW);
    esp_deep_sleep_start();
}

/* ---- clock ---- */

#ifdef CONFIG_INK_RTC_PCF85063
static i2c_master_dev_handle_t rtc;

static uint8_t bcd(int v) { return (uint8_t)(v / 10 << 4 | v % 10); }
static int unbcd(uint8_t v) { return (v >> 4) * 10 + (v & 15); }

static void rtc_open(void) {
    i2c_master_bus_config_t cfg = { .i2c_port = I2C_NUM_0, .sda_io_num = CONFIG_INK_PIN_I2C_SDA,
                                    .scl_io_num = CONFIG_INK_PIN_I2C_SCL, .clk_source = I2C_CLK_SRC_DEFAULT,
                                    .glitch_ignore_cnt = 7, .flags.enable_internal_pullup = true };
    i2c_device_config_t dev = { .dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = 0x51, .scl_speed_hz = 100000 };
    i2c_master_bus_handle_t i2c;
    if (i2c_new_master_bus(&cfg, &i2c) != ESP_OK || i2c_master_bus_add_device(i2c, &dev, &rtc) != ESP_OK) { rtc = NULL; return; }
    uint8_t reg = 0x04, t[7];
    if (i2c_master_transmit_receive(rtc, &reg, 1, t, 7, 100) != ESP_OK || (t[0] & 0x80)) return; /* clock lost power */
    ink_date d = { .year = 2000 + unbcd(t[6]), .month = unbcd(t[5] & 0x1F), .day = unbcd(t[3] & 0x3F),
                   .hour = unbcd(t[2] & 0x3F), .minute = unbcd(t[1] & 0x7F) };
    struct timeval tv = { .tv_sec = (time_t)(ink_date_to(&d) + unbcd(t[0] & 0x7F)) };
    settimeofday(&tv, NULL);
}

static void rtc_write(int64_t local_s) {
    if (!rtc) return;
    ink_date d = ink_date_from(local_s);
    uint8_t out[8] = { 0x04, bcd((int)(local_s % 60)), bcd(d.minute), bcd(d.hour), bcd(d.day),
                       (uint8_t)((d.weekday + 1) % 7), bcd(d.month), bcd(d.year % 100) };
    i2c_master_transmit(rtc, out, sizeof out, 100);
}
#endif

/* The system clock holds local time; the shell has no time zones. It keeps
 * running through deep sleep and is lost only when power is. */
static int64_t wall_s(ink_platform *p) {
    time_t t = time(NULL);
    return t > 1700000000 ? (int64_t)t : 0;
}

static bool set_wall_s(ink_platform *p, int64_t local_s) {
    struct timeval tv = { .tv_sec = (time_t)local_s };
    settimeofday(&tv, NULL);
#ifdef CONFIG_INK_RTC_PCF85063
    rtc_write(local_s);
#endif
    return true;
}

/* ---- battery ---- */

#if CONFIG_INK_PIN_BATTERY_ADC >= 0
static adc_oneshot_unit_handle_t adc;
static adc_cali_handle_t adc_cali;
static adc_channel_t adc_channel;

static void battery_open(void) {
    adc_unit_t unit;
    if (adc_oneshot_io_to_channel(CONFIG_INK_PIN_BATTERY_ADC, &unit, &adc_channel) != ESP_OK) return;
    adc_oneshot_unit_init_cfg_t init = { .unit_id = unit };
    adc_oneshot_chan_cfg_t chan = { .atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_DEFAULT };
    if (adc_oneshot_new_unit(&init, &adc) != ESP_OK || adc_oneshot_config_channel(adc, adc_channel, &chan) != ESP_OK) { adc = NULL; return; }
    adc_cali_curve_fitting_config_t cal = { .unit_id = unit, .chan = adc_channel, .atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_DEFAULT };
    if (adc_cali_create_scheme_curve_fitting(&cal, &adc_cali) != ESP_OK) adc_cali = NULL;
}

static bool battery(ink_platform *p, int *percent, bool *charging) {
    int raw = 0, mv = 0;
    if (!adc || !adc_cali || adc_oneshot_read(adc, adc_channel, &raw) != ESP_OK ||
        adc_cali_raw_to_voltage(adc_cali, raw, &mv) != ESP_OK) return false;
    mv = mv * CONFIG_INK_BATTERY_DIVIDER_X100 / 100;
    /* A single lithium cell, roughly linear between empty and full under light load. */
    int pct = (mv - 3300) * 100 / (4150 - 3300);
    *percent = pct < 0 ? 0 : pct > 100 ? 100 : pct;
    *charging = mv > 4250;
    return true;
}
#endif

/* ---- storage ---- */

static const char *books_dir = "/flash", *data_dir = "/flash/.inkos";

static void storage_open(void) {
    esp_vfs_fat_mount_config_t mount = { .format_if_mount_failed = true, .max_files = 6, .allocation_unit_size = 4096 };
#if CONFIG_INK_PIN_SD_CLK >= 0
    sdmmc_host_t host = SDMMC_HOST_DEFAULT();
    sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();
    slot.width = 1;
    slot.clk = CONFIG_INK_PIN_SD_CLK;
    slot.cmd = CONFIG_INK_PIN_SD_CMD;
    slot.d0 = CONFIG_INK_PIN_SD_D0;
    slot.flags |= SDMMC_SLOT_FLAG_INTERNAL_PULLUP;
    esp_vfs_fat_mount_config_t sd_mount = mount;
    sd_mount.format_if_mount_failed = false; /* never format someone's card */
    sdmmc_card_t *card;
    if (esp_vfs_fat_sdmmc_mount("/sd", &host, &slot, &sd_mount, &card) == ESP_OK) {
        mkdir("/sd/books", 0775);
        books_dir = "/sd/books";
        data_dir = "/sd/.inkos";
        return;
    }
    ESP_LOGW(TAG, "no SD card; using internal storage");
#endif
    wl_handle_t wl;
    if (esp_vfs_fat_spiflash_mount_rw_wl("/flash", "storage", &mount, &wl) != ESP_OK)
        ESP_LOGE(TAG, "internal storage failed to mount");
}

void app_main(void) {
#if CONFIG_INK_PIN_POWER_HOLD >= 0
    output_pin(CONFIG_INK_PIN_POWER_HOLD, 1);
#endif
    buttons_open();
    storage_open();
#ifdef CONFIG_INK_RTC_PCF85063
    rtc_open();
#endif
    if (!panel_open()) return;
    static ink_platform platform;
    platform = (ink_platform){ .board = CONFIG_INK_BOARD_NAME, .books_dir = books_dir, .data_dir = data_dir,
                               .display = &epd.display, .wait_event = wait_event, .now_ms = now_ms,
                               .wall_s = wall_s, .set_wall_s = set_wall_s, .suspend = suspend };
#if CONFIG_INK_PIN_BATTERY_ADC >= 0
    battery_open();
    platform.battery = battery;
#endif
    ink_shell_run(&platform);
}
