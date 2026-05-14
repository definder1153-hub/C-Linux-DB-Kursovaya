#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/un.h>
#include "common.h"

int main() {
    int sock = socket(AF_UNIX, SOCK_STREAM, 0);
    if (sock == -1) {
        perror("socket");
        exit(1);
    }
    
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, SOCKET_PATH, sizeof(addr.sun_path) - 1);
    
    if (connect(sock, (struct sockaddr*)&addr, sizeof(addr)) == -1) {
        perror("connect. Is server running?");
        exit(1);
    }
    
    printf("Connected to DB server.\n");
    printf("Commands:\n");
    printf("  open\n  read N\n  write N \"text\"\n  append \"text\"\n  delete N\n  list\n  exit\n\n");
    
    char input[512];
    while (1) {
        printf("> ");
        fflush(stdout);
        
        if (!fgets(input, sizeof(input), stdin)) break;
        
        // Убираем перевод строки
        input[strcspn(input, "\n")] = 0;
        
        if (strlen(input) == 0) continue;
        
        // Отправляем команду серверу
        send(sock, input, strlen(input), 0);
        
        if (strcmp(input, "exit") == 0) {
            // Получим прощальное сообщение
            Response resp;
            recv(sock, &resp, sizeof(resp), 0);
            printf("%s\n", resp.message);
            break;
        }
        
        // Получаем ответ
        Response resp;
        if (recv(sock, &resp, sizeof(resp), 0) > 0) {
            if (resp.status == 0) {
                printf("OK: %s\n", resp.message);
            } else {
                printf("ERROR: %s\n", resp.message);
            }
        } else {
            printf("Server disconnected\n");
            break;
        }
    }
    
    close(sock);
    return 0;
}