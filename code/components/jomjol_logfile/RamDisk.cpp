#include "RamDisk.h"

#include <stdlib.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_vfs_fat.h"
#include "diskio_impl.h"
#include "diskio.h"
#include "ff.h"

static const char *TAG = "RAMDISK";
static const unsigned sectorSize = 512;
static const UINT rootDirectoryEntries = 64;
static const int maxOpenFiles = 2;

static uint8_t *ramDiskData = NULL;
static LBA_t ramDiskSectorCount = 0;
static char ramDiskDrive[3] = {0};

static DSTATUS ramDiskInit(unsigned char pdrv)
{
    return 0;
}

static DSTATUS ramDiskStatus(unsigned char pdrv)
{
    return 0;
}

static DRESULT ramDiskRead(unsigned char pdrv, unsigned char *buffer, uint32_t sector, unsigned count)
{
    if ((sector + count) > ramDiskSectorCount) {
        return RES_PARERR;
    }

    memcpy(buffer, ramDiskData + (sector * sectorSize), count * sectorSize);
    return RES_OK;
}

static DRESULT ramDiskWrite(unsigned char pdrv, const unsigned char *buffer, uint32_t sector, unsigned count)
{
    if ((sector + count) > ramDiskSectorCount) {
        return RES_PARERR;
    }

    memcpy(ramDiskData + (sector * sectorSize), buffer, count * sectorSize);
    return RES_OK;
}

static DRESULT ramDiskIoctl(unsigned char pdrv, unsigned char command, void *buffer)
{
    switch (command) {
        case CTRL_SYNC:
        case CTRL_TRIM:
            return RES_OK;

        case GET_SECTOR_COUNT:
            *((LBA_t *) buffer) = ramDiskSectorCount;
            return RES_OK;

        case GET_SECTOR_SIZE:
            *((WORD *) buffer) = sectorSize;
            return RES_OK;

        case GET_BLOCK_SIZE:
            *((DWORD *) buffer) = 1;
            return RES_OK;

        default:
            return RES_PARERR;
    }
}

static const ff_diskio_impl_t ramDiskImpl = {
    .init = ramDiskInit,
    .status = ramDiskStatus,
    .read = ramDiskRead,
    .write = ramDiskWrite,
    .ioctl = ramDiskIoctl,
};

bool MountRamDisk(const char *basePath, size_t sizeBytes)
{
    BYTE pdrv = 0xFF;

    if (ff_diskio_get_drive(&pdrv) != ESP_OK) {
        ESP_LOGE(TAG, "No free FATFS drive for the RAM disk");
        return false;
    }

    ramDiskData = (uint8_t *) heap_caps_malloc(sizeBytes, MALLOC_CAP_SPIRAM);

    if (ramDiskData == NULL) {
        ESP_LOGE(TAG, "Failed to allocate %u bytes in PSRAM for the RAM disk", (unsigned) sizeBytes);
        return false;
    }

    ramDiskSectorCount = sizeBytes / sectorSize;
    ramDiskDrive[0] = (char) ('0' + pdrv);
    ramDiskDrive[1] = ':';
    ff_diskio_register(pdrv, &ramDiskImpl);

    const esp_vfs_fat_conf_t vfsConfig = {
        .base_path = basePath,
        .fat_drive = ramDiskDrive,
        .max_files = maxOpenFiles,
    };

    FATFS *fs = NULL;
    esp_err_t registerResult = esp_vfs_fat_register_cfg(&vfsConfig, &fs);

    if (registerResult != ESP_OK) {
        ESP_LOGE(TAG, "Failed to register the RAM disk at %s (%s)", basePath, esp_err_to_name(registerResult));
        ff_diskio_unregister(pdrv);
        heap_caps_free(ramDiskData);
        ramDiskData = NULL;
        return false;
    }

    const MKFS_PARM formatOptions = {
        .fmt = FM_FAT | FM_SFD,
        .n_fat = 1,
        .align = 0,
        .n_root = rootDirectoryEntries,
        .au_size = sectorSize,
    };

    void *workBuffer = malloc(FF_MAX_SS);
    FRESULT result = (workBuffer == NULL) ? FR_NOT_ENOUGH_CORE : f_mkfs(ramDiskDrive, &formatOptions, workBuffer, FF_MAX_SS);
    free(workBuffer);

    if (result == FR_OK) {
        result = f_mount(fs, ramDiskDrive, 1);
    }

    if (result != FR_OK) {
        ESP_LOGE(TAG, "Failed to format the RAM disk (FRESULT %d)", result);
        esp_vfs_fat_unregister_path(basePath);
        ff_diskio_unregister(pdrv);
        heap_caps_free(ramDiskData);
        ramDiskData = NULL;
        return false;
    }

    return true;
}

uint64_t GetRamDiskFreeBytes()
{
    DWORD freeClusters = 0;
    FATFS *fs = NULL;

    if (f_getfree(ramDiskDrive, &freeClusters, &fs) != FR_OK) {
        return 0;
    }

    return (uint64_t) freeClusters * fs->csize * sectorSize;
}