"""Compile the real network gate with pthread-backed RTOS stubs and contend it.
Checks lease separation/fairness, not the unflashed ESP32 network stack.
"""
from pathlib import Path
import subprocess
root=Path(__file__).resolve().parents[2]
source=(root/'main/spotting_service.c').read_text();app=(root/'main/main.c').read_text()
assert 'xTaskCreate(worker, "spotting", 8192, NULL, 3' in source,'Match HTTP peer priority to avoid short-wait starvation behind AIS'
assert 'connect_reason <= 3' in source and '250 + esp_random() % 500' in source,'Local congestion must not use remote-provider backoff'
assert 'esp_wifi_' not in source,'Spotting must not invoke pre-transport ESP-Hosted RPC'
assert 'else if (!atomic_load(&wifi_ready))' in source
assert 'if (next_connect < now + 5000)' in source,'Preserve 60-second startup staging'
assert 'IP_EVENT_STA_GOT_IP) {\n        spotting_service_wifi_ready(true);' in app
assert 'WIFI_EVENT_STA_DISCONNECTED) {\n        spotting_service_wifi_ready(false);' in app
out=root/'build/spotting/gate-stubs';(out/'freertos').mkdir(parents=True,exist_ok=True)
(out/'freertos/FreeRTOS.h').write_text('#pragma once\n#include <stdint.h>\ntypedef unsigned TickType_t;typedef int BaseType_t;\n#define pdTRUE 1\n#define pdMS_TO_TICKS(x) (x)\n')
(out/'freertos/semphr.h').write_text('#pragma once\n#include <pthread.h>\ntypedef pthread_mutex_t *SemaphoreHandle_t;\nSemaphoreHandle_t xSemaphoreCreateMutex(void);int xSemaphoreTake(SemaphoreHandle_t,unsigned);void xSemaphoreGive(SemaphoreHandle_t);\n')
(out/'freertos/task.h').write_text('#pragma once\nvoid vTaskDelay(unsigned);\n')
(out/'esp_timer.h').write_text('#pragma once\n#include <stdint.h>\nint64_t esp_timer_get_time(void);\n')
(out/'gate-test.c').write_text(r'''
#include "network_gate.h"
#include "freertos/semphr.h"
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <stdatomic.h>
#include <string.h>
#include <unistd.h>
SemaphoreHandle_t xSemaphoreCreateMutex(void){SemaphoreHandle_t p=malloc(sizeof(*p));pthread_mutex_init(p,NULL);return p;}
int xSemaphoreTake(SemaphoreHandle_t p,unsigned timeout){return (timeout?pthread_mutex_lock(p):pthread_mutex_trylock(p))==0;}
void xSemaphoreGive(SemaphoreHandle_t p){pthread_mutex_unlock(p);}
void vTaskDelay(unsigned ms){(void)ms;}
int64_t esp_timer_get_time(void){static atomic_llong t;return atomic_fetch_add(&t,1000001);}
static atomic_uint passed;
static void *http(void *name){for(unsigned i=0;i<100;i++){assert(network_gate_acquire_named(name,1000));assert(!strcmp(network_gate_owner(),name));assert(network_gate_stream_count()==1);network_gate_release();atomic_fetch_add(&passed,1);}return NULL;}
int main(void){assert(network_gate_init()==ESP_OK);assert(network_gate_stream_claim());assert(!network_gate_stream_claim());pthread_t threads[3];char *owners[]={"WEATHER","AIS","APRS"};for(unsigned i=0;i<3;i++)pthread_create(threads+i,NULL,http,owners[i]);for(unsigned i=0;i<3;i++)pthread_join(threads[i],NULL);assert(passed==300&&network_gate_completed()==300&&!network_gate_waiting());assert(network_gate_stream_count()==1);network_gate_stream_release();assert(!network_gate_stream_count()&&network_gate_stream_claim());network_gate_stream_release();puts("Spotting network gate PASS: one persistent stream lease, all 300 competing Weather/AIS/APRS admissions complete while connected, no retained ordinary-gate ownership.");}
''')
binary=out/'gate-test';subprocess.run(['cc','-std=c11','-fsanitize=address,undefined','-I',str(out),'-I',str(root/'test/host'),'-I',str(root/'main'),str(out/'gate-test.c'),str(root/'main/network_gate.c'),'-pthread','-o',str(binary)],check=True);subprocess.run([str(binary)],check=True)
