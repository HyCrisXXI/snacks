#include "snacks.h"

int main(void) {
    // Semilla para generar secuencias de sabores pseudoaleatorios diferentes en cada ejecución
    srand((unsigned int)time(NULL));

    pthread_t hilos[NUM_HILOS];
    cfg_hilo_t configs[NUM_HILOS];

    estaciones_init(estaciones);
    hilos_init(hilos, configs);

    struct timespec tiempo_refresco;
    clock_gettime(CLOCK_MONOTONIC, &tiempo_refresco);

    listar_fabrica(estaciones); // Permite imprimir el estado inicial en t=0 y luego cada 1s

    while (1) {
        tiempo_refresco.tv_nsec += TASA_REFRESCO_LISTA;
        normalizar_timespec(&tiempo_refresco);

        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &tiempo_refresco, NULL);
        listar_fabrica(estaciones);
    }

    return 0;
}