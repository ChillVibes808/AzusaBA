#include "Config.h"
#include <cstdio>

#include "../Tools/Syscalls.h"

sConfig Config;

void reset_config() {
    sConfig defaultConfig;
    Config = defaultConfig;
}

int save_config(const char* filename) {
    int fd = sys_open(filename, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd < 0) {
        return -1;
    }

    ssize_t written = sys_write(fd, &Config, sizeof(Config));
    sys_close(fd);

    return (written == sizeof(Config)) ? 0 : -1;
}

int load_config(const char* filename) {
    int fd = sys_open(filename, O_RDONLY, 0);
    if (fd < 0) {
        reset_config();
        return -1;
    }

    ssize_t read = sys_read(fd, &Config, sizeof(Config));
    sys_close(fd);

    if (read != sizeof(Config)) {
        reset_config();
        return -1;
    }

    return 0;
}
