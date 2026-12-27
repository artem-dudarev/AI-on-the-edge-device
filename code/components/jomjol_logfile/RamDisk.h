#pragma once

#ifndef RAMDISK_H
#define RAMDISK_H

#include <stddef.h>
#include <stdint.h>

bool MountRamDisk(const char *basePath, size_t sizeBytes);
uint64_t GetRamDiskFreeBytes();

#endif //RAMDISK_H