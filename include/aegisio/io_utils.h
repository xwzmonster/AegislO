#ifndef AEGISIO_LAB_IO_UTILS_H
#define AEGISIO_LAB_IO_UTILS_H

#include<cstddef>

bool write_all(int fd, const char* data, std::size_t size);

bool set_nonblocking(int fd);
#endif