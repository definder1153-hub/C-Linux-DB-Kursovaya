#ifndef COMMON_H
#define COMMON_H

#define MAX_NAME_LEN 64
#define MAX_COMMAND_LEN 10
#define RECORD_SIZE 256  // Фиксированный размер записи
#define SOCKET_PATH "/tmp/db_socket"

typedef enum {
    CMD_OPEN = 1,
    CMD_READ,
    CMD_WRITE,
    CMD_APPEND,
    CMD_DELETE,
    CMD_LIST,
    CMD_EXIT
} Command;

typedef struct {
    int status;   // 0 - успех, -1 - ошибка
    char message[256];
} Response;

#endif