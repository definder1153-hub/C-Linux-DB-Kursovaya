#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <pthread.h>
#include "common.h"
#include "db.h"

// Функция для отправки ответа клиенту
void send_response(int client_fd, int status, const char* message) {
    Response resp;
    resp.status = status;
    strncpy(resp.message, message, sizeof(resp.message) - 1);
    send(client_fd, &resp, sizeof(resp), 0);
}

// Глобальная переменная для сбора списка записей
static char list_buffer[4096];

// Функция-колбэк для db_list_all
void collect_record(void* data) {
    char* rec = (char*)data;
    char line[RECORD_SIZE + 20];
    snprintf(line, sizeof(line), "[%s]\n", rec);
    strncat(list_buffer, line, sizeof(list_buffer) - strlen(list_buffer) - 1);
}

// Функция для извлечения текста из кавычек
void extract_quoted_text(char* input, char* output, int max_len) {
    char* start = strchr(input, '"');
    if (start) {
        char* end = strchr(start + 1, '"');
        if (end) {
            int len = end - start - 1;
            if (len > max_len - 1) len = max_len - 1;
            strncpy(output, start + 1, len);
            output[len] = '\0';
            return;
        }
    }
    // Если кавычек нет, просто копируем как есть (обрезая пробелы)
    while (*input == ' ') input++;
    strncpy(output, input, max_len - 1);
    output[max_len - 1] = '\0';
}

// Обработка одной команды
void handle_command(int client_fd, char* cmd, char* arg1, char* arg2) {
    if (strcmp(cmd, "open") == 0) {
        if (db_open("database.dat", RECORD_SIZE) == 0) {
            send_response(client_fd, 0, "Database opened/created");
        } else {
            send_response(client_fd, -1, "Failed to open database");
        }
    }
    else if (strcmp(cmd, "read") == 0 && arg1[0]) {
        int num = atoi(arg1);
        char buffer[RECORD_SIZE];
        memset(buffer, 0, RECORD_SIZE);
        
        if (db_goto(num) && db_read(buffer)) {
            char msg[RECORD_SIZE + 50];
            snprintf(msg, sizeof(msg), "Record %d: %s", num, buffer);
            send_response(client_fd, 0, msg);
        } else {
            send_response(client_fd, -1, "Read failed (invalid record?)");
        }
    }
    else if (strcmp(cmd, "write") == 0 && arg1[0]) {
        int num = atoi(arg1);
        
        // Извлекаем текст из arg2 (который может содержать кавычки)
        char text[RECORD_SIZE];
        memset(text, 0, RECORD_SIZE);
        extract_quoted_text(arg2, text, RECORD_SIZE);
        
        // Если текст пустой, пробуем извлечь из оставшейся части команды
        if (strlen(text) == 0 && strlen(arg2) > 0) {
            strncpy(text, arg2, RECORD_SIZE - 1);
        }
        
        // Подготавливаем запись фиксированной длины
        char buffer[RECORD_SIZE];
        memset(buffer, 0, RECORD_SIZE);
        strncpy(buffer, text, RECORD_SIZE - 1);
        
        if (db_goto(num) && db_write(buffer)) {
            char msg[100];
            snprintf(msg, sizeof(msg), "Write successful to record %d", num);
            send_response(client_fd, 0, msg);
        } else {
            send_response(client_fd, -1, "Write failed");
        }
    }
    else if (strcmp(cmd, "append") == 0) {
        // Извлекаем текст из arg1
        char text[RECORD_SIZE];
        memset(text, 0, RECORD_SIZE);
        extract_quoted_text(arg1, text, RECORD_SIZE);
        
        // Если текст пустой, пробуем использовать arg1 как есть
        if (strlen(text) == 0 && strlen(arg1) > 0) {
            strncpy(text, arg1, RECORD_SIZE - 1);
        }
        
        char buffer[RECORD_SIZE];
        memset(buffer, 0, RECORD_SIZE);
        strncpy(buffer, text, RECORD_SIZE - 1);
        
        if (db_append(buffer)) {
            send_response(client_fd, 0, "Append successful");
        } else {
            send_response(client_fd, -1, "Append failed");
        }
    }
    else if (strcmp(cmd, "delete") == 0 && arg1[0]) {
        int num = atoi(arg1);
        if (db_delete(num) == 0) {
            send_response(client_fd, 0, "Delete successful");
        } else {
            send_response(client_fd, -1, "Delete failed");
        }
    }
    else if (strcmp(cmd, "list") == 0) {
        // Очищаем буфер для сбора списка
        list_buffer[0] = '\0';
        db_list_all(collect_record);
        
        if (strlen(list_buffer) == 0) {
            strcpy(list_buffer, "(empty)");
        }
        send_response(client_fd, 0, list_buffer);
    }
    else if (strcmp(cmd, "exit") == 0) {
        db_close();
        send_response(client_fd, 0, "Goodbye");
    }
    else {
        send_response(client_fd, -1, "Unknown command. Available: open, read, write, append, delete, list, exit");
    }
}

// Функция для парсинга команды с поддержкой кавычек
void parse_command(char* input, char* cmd, char* arg1, char* arg2) {
    cmd[0] = arg1[0] = arg2[0] = '\0';
    
    // Пропускаем пробелы в начале
    while (*input == ' ') input++;
    
    // Извлекаем команду
    int i = 0;
    while (input[i] && input[i] != ' ') {
        cmd[i] = input[i];
        i++;
    }
    cmd[i] = '\0';
    
    // Пропускаем пробелы после команды
    while (input[i] == ' ') i++;
    if (!input[i]) return;
    
    // Проверяем, начинается ли аргумент с кавычки
    if (input[i] == '"') {
        // Извлекаем текст в кавычках для arg1
        int j = 0;
        i++; // пропускаем открывающую кавычку
        while (input[i] && input[i] != '"') {
            arg1[j++] = input[i++];
        }
        arg1[j] = '\0';
        if (input[i] == '"') i++;
        
        // Пропускаем пробелы после закрывающей кавычки
        while (input[i] == ' ') i++;
        
        // Если есть второй аргумент (тоже в кавычках)
        if (input[i] == '"') {
            i++;
            j = 0;
            while (input[i] && input[i] != '"') {
                arg2[j++] = input[i++];
            }
            arg2[j] = '\0';
        }
    } else {
        // Обычный аргумент без кавычек
        int j = 0;
        while (input[i] && input[i] != ' ') {
            arg1[j++] = input[i++];
        }
        arg1[j] = '\0';
        
        // Пропускаем пробелы
        while (input[i] == ' ') i++;
        
        // Второй аргумент (может быть с кавычками или без)
        if (input[i]) {
            if (input[i] == '"') {
                i++;
                j = 0;
                while (input[i] && input[i] != '"') {
                    arg2[j++] = input[i++];
                }
                arg2[j] = '\0';
            } else {
                j = 0;
                while (input[i] && input[i] != ' ') {
                    arg2[j++] = input[i++];
                }
                arg2[j] = '\0';
            }
        }
    }
}

// Функция потока для каждого клиента
void* client_handler(void* arg) {
    int client_fd = *(int*)arg;
    free(arg);
    
    char buffer[512];
    int n;
    
    while ((n = recv(client_fd, buffer, sizeof(buffer) - 1, 0)) > 0) {
        buffer[n] = '\0';
        
        // Удаляем символ новой строки
        buffer[strcspn(buffer, "\n")] = '\0';
        
        // Парсим команду
        char cmd[MAX_COMMAND_LEN], arg1[256], arg2[RECORD_SIZE];
        parse_command(buffer, cmd, arg1, arg2);
        
        handle_command(client_fd, cmd, arg1, arg2);
    }
    
    close(client_fd);
    return NULL;
}

int main() {
    // Удаляем старый сокет, если есть
    unlink(SOCKET_PATH);
    
    int server_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (server_fd == -1) {
        perror("socket");
        exit(1);
    }
    
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, SOCKET_PATH, sizeof(addr.sun_path) - 1);
    
    if (bind(server_fd, (struct sockaddr*)&addr, sizeof(addr)) == -1) {
        perror("bind");
        exit(1);
    }
    
    if (listen(server_fd, 5) == -1) {
        perror("listen");
        exit(1);
    }
    
    printf("Server listening on %s\n", SOCKET_PATH);
    printf("Press Ctrl+C to stop the server\n\n");
    
    while (1) {
        int client_fd = accept(server_fd, NULL, NULL);
        if (client_fd == -1) {
            perror("accept");
            continue;
        }
        
        pthread_t thread;
        int* pclient = malloc(sizeof(int));
        if (!pclient) {
            close(client_fd);
            continue;
        }
        *pclient = client_fd;
        pthread_create(&thread, NULL, client_handler, pclient);
        pthread_detach(thread);
    }
    
    close(server_fd);
    return 0;
}