
#ifndef MFRC522_H_
#define MFRC522_H_
 
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
 
#ifdef __cplusplus
extern "C" {
#endif

#define RFID_TASK_SIZE       0
#define RFID_TASK_PRIORITY   0 

typedef struct {
    QueueHandle_t queue;
} rfid_input_t;

typedef struct {
    uint64_t uid;   // TODO: Support different UID sizes?
    int name_size;
    char *name;
} rfid_data_t;

void rfid_task(void *arg);



#ifdef __cplusplus
}
#endif

#endif /* MFRC522_H_ */