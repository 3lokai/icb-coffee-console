#include "sd_test.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "bsp/esp32_s3_touch_lcd_4_3c.h"
#include "esp_check.h"
#include "esp_random.h"
#include "ff.h"
#include "sdmmc_cmd.h"

#ifdef CONFIG_BSP_SD_FORMAT_ON_MOUNT_FAIL
#error "Sprint 0 must never format the SD card"
#endif

static const char *TAG = "sd_test";
static bool mounted;

esp_err_t sd_test_mount_inspect(void)
{
    // Official 4.3C 05_sd example drives EXIO4 high before SDMMC mount.
    esp_io_expander_handle_t io = bsp_io_expander_init();
    ESP_RETURN_ON_FALSE(io, ESP_FAIL, TAG, "Expander unavailable");
    ESP_RETURN_ON_ERROR(esp_io_expander_set_dir(io, IO_EXPANDER_PIN_NUM_4,
                                              IO_EXPANDER_OUTPUT), TAG, "SD control direction");
    ESP_RETURN_ON_ERROR(esp_io_expander_set_level(io, IO_EXPANDER_PIN_NUM_4, 1), TAG, "SD control");
    ESP_RETURN_ON_ERROR(bsp_sdcard_mount(), TAG, "Mount failed; no formatting attempted");
    mounted = true;
    sdmmc_card_print_info(stdout, bsp_sdcard);
    // This application mounts only one FAT volume, allocated as drive 0.
    DWORD free_clusters;
    FATFS *fs;
    if (f_getfree("0:", &free_clusters, &fs) == FR_OK) {
        const char *type = fs->fs_type == FS_FAT32 ? "FAT32" :
                           fs->fs_type == FS_FAT16 ? "FAT16" :
                           fs->fs_type == FS_FAT12 ? "FAT12" : "other";
        ESP_LOGI(TAG, "Filesystem: %s; free clusters: %lu", type, (unsigned long)free_clusters);
    }
    DIR *directory = opendir(BSP_SD_MOUNT_POINT);
    ESP_RETURN_ON_FALSE(directory, ESP_FAIL, TAG, "Cannot list root");
    struct dirent *entry;
    unsigned count = 0;
    while ((entry = readdir(directory)) != NULL && count < 32) {
        ESP_LOGI(TAG, "Existing root entry: %s", entry->d_name);
        ++count;
    }
    closedir(directory);
    ESP_LOGI(TAG, "Read-only inspection complete (up to 32 entries); no files created");
    return ESP_OK;
}

esp_err_t sd_test_write_read_delete(void)
{
    ESP_RETURN_ON_FALSE(mounted, ESP_ERR_INVALID_STATE, TAG, "Card not mounted");
    char path[64];
    snprintf(path, sizeof(path), BSP_SD_MOUNT_POINT "/%08" PRIX32 ".TST", esp_random());
    int fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0600);
    ESP_RETURN_ON_FALSE(fd >= 0, ESP_FAIL, TAG, "Exclusive create failed: errno %d", errno);
    static const char payload[] = "Coffee Console SD round-trip test\n";
    bool ok = write(fd, payload, sizeof(payload)) == sizeof(payload);
    if (fsync(fd) != 0) ok = false;
    if (close(fd) != 0) ok = false;
    if (ok) {
        char actual[sizeof(payload)];
        fd = open(path, O_RDONLY);
        if (fd < 0) {
            ok = false;
        } else {
            ok = read(fd, actual, sizeof(actual)) == sizeof(actual) &&
                 memcmp(actual, payload, sizeof(payload)) == 0;
            if (close(fd) != 0) ok = false;
        }
    }
    // Only delete the file exclusively created by this invocation.
    if (unlink(path) != 0) {
        ESP_LOGE(TAG, "Could not remove our test file: %s", path);
        ok = false;
    }
    ESP_LOGI(TAG, "Write/read/delete: %s", ok ? "PASS" : "FAIL");
    return ok ? ESP_OK : ESP_FAIL;
}
