#ifndef SNACKS_H
#define SNACKS_H

#include <pthread.h>
#include <stdbool.h>
#include <unistd.h>
#include <stdlib.h>
#include <signal.h>
#include <string.h>
#include <stdio.h>
#include <time.h>

#define CAPACIDAD_ESTACION 10
#define NS_POR_SEGUNDO 1000000000L

// Tiempos de producción y permanencia mínima en nanosegundos (enteros puros)
#define timeT (3L * NS_POR_SEGUNDO / 6L) // 0.5 segundos (en enunciado base: 3s)
#define timeM (2L * timeT / 3L)          // Relación obligatoria: timeM = 2/3 * timeT
#define time_Extrusion_M (1L * NS_POR_SEGUNDO)
#define time_Extrusion_T (1L * NS_POR_SEGUNDO)
#define time_Fritura     (3L * NS_POR_SEGUNDO)
#define time_Sazon       (1L * NS_POR_SEGUNDO)
#define time_Calidad_G   (1L * NS_POR_SEGUNDO)
#define time_Calidad_P   (1L * NS_POR_SEGUNDO)
#define time_Calidad_S   (1L * NS_POR_SEGUNDO)

#define temp_Fritura 180
#define NUM_ESTACIONES 8
#define NUM_HILOS 11

typedef enum { TIPO_MAIZ, TIPO_TRIGO } tipo_snack_t;
typedef enum { SABOR_SUAVE, SABOR_PICANTE } sabor_snack_t;
typedef enum {
    FINAL_MP, // Maíz Picante
    FINAL_MS, // Maíz Suave
    FINAL_T,  // Trigo Suave
    NUM_TIPOS_FINAL
} tipo_final_t;

typedef enum {
    EXTRUSION_M,
    EXTRUSION_T,
    FRITURA,
    SAZON_P,
    SAZON_S,
    CALIDAD_G,
    CALIDAD_P,
    CALIDAD_S
} id_estacion_t;

// Configuración genérica para optimizar el lanzamiento y reutilización de hilos
typedef struct {
    void *(*funcion)(void *);     // Puntero a la función que ejecutará el hilo
    id_estacion_t origen;         // Estación de la que extrae
    id_estacion_t destino;        // Estación en la que inserta
    int filtro_tipo;              // Tipo de snack a filtrar (-1 si no filtra por tipo)
    int filtro_sabor;             // Sabor de snack a filtrar (-1 si no filtra por sabor)
    tipo_final_t indice_contador; // Lleva la cuenta de cuántos han salido en MP, MS y T
} cfg_hilo_t;

typedef struct {
    int id;
    tipo_snack_t tipo;
    sabor_snack_t sabor;
    struct timespec tiempo_entrada;
} snack_t;

typedef struct {
    id_estacion_t id;
    snack_t snacks[CAPACIDAD_ESTACION];
    int idx_entrada;
    int idx_salida;
    int num_snacks;
    pthread_mutex_t mutex;
    pthread_cond_t cond_no_lleno;
    pthread_cond_t cond_no_vacio;
} estacion_t;

extern estacion_t estaciones[NUM_ESTACIONES];

// Inicialización de estructuras e hilos
void estaciones_init(estacion_t *estaciones);
void hilos_init(pthread_t *hilos, cfg_hilo_t *configs);

// Funciones de hilos
void *hilo_productor(void *arg);
void *hilo_paso_simple(void *arg);
void *hilo_sazonador(void *arg);
void *hilo_calidad_g(void *arg);
void *hilo_calidad_ps(void *arg);
void *hilo_consumidor_final(void *arg);

// Monitorización
void listar_fabrica(estacion_t *estaciones);

#endif