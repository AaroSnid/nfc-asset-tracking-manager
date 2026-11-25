
#ifndef MFRC522_H_
#define MFRC522_H_
 
#include <stdbool.h>
 
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
 
#ifdef __cplusplus
extern "C" {
#endif

#define RFID_TASK_SIZE       0
#define RFID_TASK_PRIORITY   0 


void rfid_task(void *arg);



#ifdef __cplusplus
}
#endif

#endif /* MFRC522_H_ */