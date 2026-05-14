#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/un.h>
#include "common.h"

int main() {
    int sock = socket(AF_UNIX, SOCK_STREAM, 0); //создаем трубу получаем дескриптор сокета
    if (sock == -1) { //проверка на ошибку
        perror("socket"); //если -1 - ошибка, выводим ее 
        exit(1); //завешаем программу с кодом 1
    }
    
    struct sockaddr_un addr; //объявляем структуру сокета
    memset(&addr, 0, sizeof(addr)); //зануляем всю структуру созданного сокета
    addr.sun_family = AF_UNIX; // указываем что это unix сокет
    strncpy(addr.sun_path, SOCKET_PATH, sizeof(addr.sun_path) - 1); //копирует путь к сокету, путь, завершающий ноль
    
    if (connect(sock, (struct sockaddr*)&addr, sizeof(addr)) == -1) { //попытка подключения, если нет возвр -1 и закрываемся
        perror("connect. Is server running?");
        exit(1);
    }
    //иначе(подключились) выводим справку
    printf("=== Database Client ===\n");
    printf("Connected to DB server.\n\n");
    printf("Commands:\n");
    printf("  open                - open/create database\n");
    printf("  read N              - read record number N\n");
    printf("  write N \"text\"      - write text to record N\n");
    printf("  append \"text\"       - append record at the end\n");
    printf("  delete N            - delete record number N\n");
    printf("  list                - show all records\n");
    printf("  exit                - exit client\n\n");

    
    char input[512]; //буффер ввода
    while (1) { //бесконечный цикл для работы приложения
        printf("> ");
        fflush(stdout);
        
        if (!fgets(input, sizeof(input), stdin)) break; //читаем что вводит пользователь
        
        input[strcspn(input, "\n")] = 0; // Убираем перевод строки
        
        if (strlen(input) == 0) continue; // если строка пустая, перелистнем цикл к след шагу, будем ждать ввод заново
        
        send(sock, input, strlen(input), 0); // Отправляем команду серверу{кому, что, сколько, флаг обычного режима}
        
        if (strcmp(input, "exit") == 0) { //проверяем не exit ли введен
            Response resp; //структура для ответа от сервера
            recv(sock, &resp, sizeof(resp), 0); //читаем ответ, {от кого, что, сколько, флаг обычного режима}

            printf("%s\n", resp.message); //выводим ответ
            break; //закрываемся
        }
        
        Response resp; //структура для ответа от сервера
        if (recv(sock, &resp, sizeof(resp), 0) > 0) { // получаем ответ, если больше 0, идем дальше
            if (resp.status == 0) { //если 0 все хорошо, если 1 ошибка
                printf("Server: \n%s\n", resp.message); //выводим ОК - значит ответ есть + выводим ответ
            } else {
                printf("ERROR: %s\n", resp.message); //иначе ERROR, выводим ошибку из ответа
            }
        } else {
            printf("Server disconnected\n"); //Иначе связи нет, сообщаем
            break; //отрубаемся
        }
    }
    
    close(sock); //закрываем сокет
    return 0; //возвращаем 0 по стандарту
}