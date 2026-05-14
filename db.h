#ifndef DB_H
#define DB_H

#include <sys/types.h>

int db_open(const char* filename, int recsize);
void db_close(void);
int db_goto(int record_num);
int db_read(void* dest);
int db_write(void* src);
int db_append(void* src);
int db_delete(int record_num);
int db_record_count(void);
void db_list_all(void (*printer)(int id, void* data));

#endif