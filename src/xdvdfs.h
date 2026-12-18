#ifndef XDVDFS_H
#define XDVDFS_H

#include <stdbool.h>
#include <stdint.h>

#define XDVDFS_SECTOR_SIZE 2048u
#define XDVDFS_DESCRIPTOR_SECTOR 32u

bool xdvdfs_is_volume_descriptor(const uint8_t sector[XDVDFS_SECTOR_SIZE]);

#endif
