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

#define CAPACIDAD_ESTACION 99
#define NS_POR_SEGUNDO 1000000000L
#define TASA_REFRESCO_LISTA (1L * NS_POR_SEGUNDO / 4L) // Tasa de refresco del listado de fábrica
#define ESCALA_TIEMPO 0.001 // Cuán rápido va toda la fábrica (+ equivale a más lento)

// Tiempos de producción y permanencia mínima en nanosegundos (enteros puros)
#define timeT (long)((3L * NS_POR_SEGUNDO / 6) * ESCALA_TIEMPO) // 3 segundos (en enunciado base: 3s)
#define timeM (long)((2L * timeT / 3L) * ESCALA_TIEMPO)          // Relación obligatoria: timeM = 2/3 * timeT
#define time_Extrusion_M (long)((1L * NS_POR_SEGUNDO) * ESCALA_TIEMPO)
#define time_Extrusion_T (long)((1L * NS_POR_SEGUNDO) * ESCALA_TIEMPO)
#define time_Fritura     (long)((1L * NS_POR_SEGUNDO) * ESCALA_TIEMPO)
#define time_Sazon       (long)((1L * NS_POR_SEGUNDO) * ESCALA_TIEMPO)
#define time_Calidad_G   (long)((1L * NS_POR_SEGUNDO) * ESCALA_TIEMPO)
#define time_Calidad_P   (long)((1L * NS_POR_SEGUNDO) * ESCALA_TIEMPO)
#define time_Calidad_S   (long)((1L * NS_POR_SEGUNDO) * ESCALA_TIEMPO)

#define temp_Fritura 180 // Variable decorativa ya que es una simulación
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

// Auxiliar
void normalizar_timespec(struct timespec *ts);

#endif