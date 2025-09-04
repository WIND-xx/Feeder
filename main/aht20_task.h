#ifndef AHT20_TASK_H_
#define AHT20_TASK_H_
#include "common.h"
#include "aht20.h"
typedef struct aht20_data
{
    char humidity[10];
    char temperature[10];
} aht20_data_t;
extern QueueHandle_t aht20_queue; // aht20队列

void aht20_init(void);

#endif