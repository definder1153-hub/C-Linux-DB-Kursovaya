#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <pthread.h>
#include "common.h"
#include "db.h"

void send_response(int client_fd, int status, const char* message) {
    Response resp;
    resp.status = status;
    strncpy(resp.message, message, sizeof(resp.message) - 1);
    send(client_fd, &resp, sizeof(resp), 0);
}

static char list_buffer[4096];

void collect_record(int id, void* data) {
    char* rec = (char*)data;
    char line[RECORD_SIZE + 20];
    snprintf(line, sizeof(line), "[%d] = %s\n", id, rec);
    strncat(list_buffer, line, sizeof(list_buffer) - strlen(list_buffer) - 1);
}

// Функция для удаления кавычек
void strip_quotes(char* str) {
    if (!str) return;
    int len = strlen(str);
    if (len >= 2 && str[0] == '"' && str[len-1] == '"') {
        // Сдвигаем строку влево, убирая первую и последнюю кавычки
        memmove(str, str + 1, len - 1);
        str[len - 2] = '\0';
    }
}

void handle_command(int client_fd, char* cmd, char* arg1, char* arg2) {
    printf("Client id = %d DEBUG: cmd='%s' arg1='%s' arg2='%s'\n",client_fd-3, cmd, arg1, arg2);
    
    if (strcmp(cmd, "open") == 0) {
        if (db_open("database.dat", RECORD_SIZE) == 0) {
            send_response(client_fd, 0, "Database opened/created");
        } else {
            send_response(client_fd, -1, "Failed to open database");
        }
    }
    else if (strcmp(cmd, "read") == 0) {
        int num = atoi(arg1);
        char buffer[RECORD_SIZE];
        memset(buffer, 0, RECORD_SIZE);
        
        if (num > 0 && db_goto(num) && db_read(buffer)) {
            char msg[RECORD_SIZE + 50];
            snprintf(msg, sizeof(msg), "Record %d: %s", num, buffer);
            send_response(client_fd, 0, msg);
        } else {
            send_response(client_fd, -1, "Read failed");
        }
    }
    else if (strcmp(cmd, "write") == 0) {
    int num = atoi(arg1);
    
    // Удаляем кавычки из arg2
    strip_quotes(arg2);
    
    char buffer[RECORD_SIZE];
    memset(buffer, 0, RECORD_SIZE);
    strncpy(buffer, arg2, RECORD_SIZE - 1);
    
    printf("DEBUG: Writing to record %d: '%s' (after strip)\n", num, buffer);
    
    if (num > 0 && db_goto(num) && db_write(buffer)) {
        char msg[100];
        snprintf(msg, sizeof(msg), "Write successful to record %d", num);
        printf("DEBUG: Sending SUCCESS response\n");  // ДОБАВИТЬ
        send_response(client_fd, 0, msg);
    } else {
        printf("DEBUG: Sending ERROR response\n");     // ДОБАВИТЬ
        printf("DEBUG: db_goto result: %d\n", db_goto(num));  // ДОБАВИТЬ
        send_response(client_fd, -1, "Write failed");
    }
    }
    else if (strcmp(cmd, "append") == 0) {
        // Удаляем кавычки из arg1
        strip_quotes(arg1);
        
        char buffer[RECORD_SIZE];
        memset(buffer, 0, RECORD_SIZE);
        strncpy(buffer, arg1, RECORD_SIZE - 1);
        
        if (db_append(buffer)) {
            send_response(client_fd, 0, "Append successful");
        } else {
            send_response(client_fd, -1, "Append failed");
        }
    }
    else if (strcmp(cmd, "delete") == 0) {
        int num = atoi(arg1);
        if (db_delete(num) == 0) {
            send_response(client_fd, 0, "Delete successful");
        } else {
            send_response(client_fd, -1, "Delete failed");
        }
    }
    else if (strcmp(cmd, "list") == 0) {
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
        send_response(client_fd, -1, "Unknown command");
    }
}

void* client_handler(void* arg) {
    int client_fd = *(int*)arg;
    free(arg);
    
    char buffer[512];
    int n;
    
    while ((n = recv(client_fd, buffer, sizeof(buffer) - 1, 0)) > 0) {
        buffer[n] = '\0';
        buffer[strcspn(buffer, "\n")] = '\0';
        
        // Простой парсинг
        char cmd[MAX_COMMAND_LEN], arg1[256], arg2[RECORD_SIZE];
        cmd[0] = arg1[0] = arg2[0] = '\0';
        
        // Ищем первое слово (команда)
        char* space = strchr(buffer, ' ');
        if (space) {
            int cmd_len = space - buffer;
            strncpy(cmd, buffer, cmd_len);
            cmd[cmd_len] = '\0';
            
            // Ищем аргументы
            char* rest = space + 1;
            
            // Пробуем найти первый аргумент
            if (*rest == '"') {
                // Текст в кавычках
                rest++;
                char* end_quote = strchr(rest, '"');
                if (end_quote) {
                    int len = end_quote - rest;
                    strncpy(arg1, rest, len);
                    arg1[len] = '\0';
                    rest = end_quote + 1;
                    
                    // Второй аргумент (может быть в кавычках)
                    while (*rest == ' ') rest++;
                    if (*rest == '"') {
                        rest++;
                        end_quote = strchr(rest, '"');
                        if (end_quote) {
                            len = end_quote - rest;
                            strncpy(arg2, rest, len);
                            arg2[len] = '\0';
                        }
                    } else if (*rest) {
                        // Обычный текст без кавычек
                        char* space2 = strchr(rest, ' ');
                        if (space2) {
                            len = space2 - rest;
                            strncpy(arg2, rest, len);
                            arg2[len] = '\0';
                        } else {
                            strcpy(arg2, rest);
                        }
                    }
                }
            } else {
                // Обычные аргументы без кавычек
                int i = 0;
                while (rest[i] && rest[i] != ' ') {
                    arg1[i] = rest[i];
                    i++;
                }
                arg1[i] = '\0';
                
                if (rest[i] == ' ') {
                    i++;
                    int j = 0;
                    while (rest[i]) {
                        arg2[j++] = rest[i++];
                    }
                    arg2[j] = '\0';
                }
            }
        } else {
            // Нет аргументов
            strcpy(cmd, buffer);
        }
        
        handle_command(client_fd, cmd, arg1, arg2);
    }
    
    close(client_fd);
    return NULL;
}

int main() {
    unlink(SOCKET_PATH); //закрываем файл сокета, если такой образовался, чтоб не было ошибки, что такой сокет уже есть
    
    int server_fd = socket(AF_UNIX, SOCK_STREAM, 0); // пытаемся создать сокет, если ответ -1 ошибка, выводим ее
    if (server_fd == -1) {
        perror("socket");
        exit(1);
    }
    
    struct sockaddr_un addr; // в целом всё тоже самое делаем что и в клиенте
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, SOCKET_PATH, sizeof(addr.sun_path) - 1);
    
    if (bind(server_fd, (struct sockaddr*)&addr, sizeof(addr)) == -1) { // пытаемся привязать сокет к файлу
        perror("bind");
        exit(1);
    }
    
    if (listen(server_fd, 5) == -1) { //переводим сокет в режим ожидания, 5 подключений максимум, иначе выводим ошибку, закрываемся
        perror("listen");
        exit(1);
    }
    
    printf("Server listening on %s\n", SOCKET_PATH); //все хорошо - логируем
    printf("Press Ctrl+C to stop the server\n\n");
    
    while (1) { //бесконечный цикл для сервера
        int client_fd = accept(server_fd, NULL, NULL); //accept - ждет подключения и заносим новый сокет в client_fd
        if (client_fd == -1) { //если ошибка, выводим ее
            perror("accept");
            continue; //перелистываем цикл к след шагу и повторяем все действия
        }
        
        pthread_t thread; //определяем поток
        int* pclient = malloc(sizeof(int)); // выделяем именно указатель на память для клиента, а не значение переменной, чтоб не было ошибки, что оба клиента с id 4
        if (!pclient) { // если malloc не отработал, закрываем коннект, снова перелистываем цикл
            close(client_fd);
            continue;
        }
        *pclient = client_fd; //в память помещаем значение дескриптора
        printf("Connect client: %d\n", client_fd-3);//-3 - тк 3 дескрипторы сразу заняты, stdin(0), stout(1), stderr(2), (3) для сервера, (4)первый клиент -3 для читаемости
        pthread_create(&thread, NULL, client_handler, pclient); // создаем поток, указываем основную функцию в потоке у нас client_handler
        pthread_detach(thread); // отсоединяем поток от основы
    }
    return 0;
}