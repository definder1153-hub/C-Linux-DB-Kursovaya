#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include "db.h"

typedef struct {
    char filename[256];
    int fd;
    int recsize;
} DBHandle;

static DBHandle db = { "", -1, 0 };

int db_open(const char* filename, int recsize) {
    if (db.fd != -1) {
        close(db.fd);
    }
    
    strncpy(db.filename, filename, sizeof(db.filename) - 1);
    db.recsize = recsize;
    
    // O_RDWR | O_CREAT - открыть или создать, владелец может читать/писать
    db.fd = open(filename, O_RDWR | O_CREAT, 0644);
    if (db.fd == -1) {
        return -1;
    }
    return 0;
}

void db_close(void) {
    if (db.fd != -1) {
        close(db.fd);
        db.fd = -1;
        // Если файл пустой и это была временная БД — удалим
        if (db_record_count() == 0) {
            unlink(db.filename);
        }
    }
}

int db_record_count(void) {
    if (db.fd == -1) return -1;
    off_t end = lseek(db.fd, 0, SEEK_END);
    if (end == -1) return -1;
    return end / db.recsize;
}

int db_goto(int record_num) {
    if (db.fd == -1) return -1;
    // record_num: 1-based, специальное значение 0 -> в конец
    if (record_num == 0) {
        lseek(db.fd, 0, SEEK_END);
        return 1;
    }
    int count = db_record_count();
    if (record_num < 1 || record_num > count) {
        return 0;
    }
    off_t offset = (record_num - 1) * db.recsize;
    lseek(db.fd, offset, SEEK_SET);
    return 1;
}

int db_read(void* dest) {
    if (db.fd == -1) return 0;
    ssize_t n = read(db.fd, dest, db.recsize);
    return (n == db.recsize);
}

int db_write(void* src) {
    if (db.fd == -1) return 0;
    ssize_t n = write(db.fd, src, db.recsize);
    return (n == db.recsize);
}

int db_append(void* src) {
    if (db.fd == -1) return 0;
    lseek(db.fd, 0, SEEK_END);
    ssize_t n = write(db.fd, src, db.recsize);
    return (n == db.recsize);
}

int db_delete(int record_num) {
    if (db.fd == -1) return -1;
    
    int count = db_record_count();
    if (record_num < 1 || record_num > count) {
        return -1;
    }
    
    // Сдвигаем все записи после удаляемой на одну позицию влево
    char* buffer = malloc(db.recsize);
    if (!buffer) return -1;
    
    for (int i = record_num; i < count; i++) {
        off_t src_offset = i * db.recsize;
        off_t dst_offset = (i - 1) * db.recsize;
        lseek(db.fd, src_offset, SEEK_SET);
        if (read(db.fd, buffer, db.recsize) != db.recsize) {
            free(buffer);
            return -1;
        }
        lseek(db.fd, dst_offset, SEEK_SET);
        if (write(db.fd, buffer, db.recsize) != db.recsize) {
            free(buffer);
            return -1;
        }
    }
    
    // Усекаем файл
    ftruncate(db.fd, (count - 1) * db.recsize);
    free(buffer);
    return 0;
}

void db_list_all(void (*printer)(void* data)) {
    if (db.fd == -1 || !printer) return;
    
    int count = db_record_count();
    char* buffer = malloc(db.recsize);
    if (!buffer) return;
    
    for (int i = 1; i <= count; i++) {
        db_goto(i);
        if (db_read(buffer)) {
            printer(buffer);
        }
    }
    free(buffer);
}