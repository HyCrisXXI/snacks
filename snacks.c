#include "snacks.h"

// Mutex y variables de condición globales
pthread_mutex_t mutex_id             = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t mutex_producidos     = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t mutex_terminados     = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t mutex_salida_sazon   = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t  cond_hay_sazonados   = PTHREAD_COND_INITIALIZER;

// Contadores globales de producción
int siguiente_id_snack = 1;
int total_snacks_producidos = 0;
int snacks_terminados[3] = {0};

estacion_t estaciones[NUM_ESTACIONES];

static const long TIEMPOS_ESTACION[NUM_ESTACIONES] = {
    [EXTRUSION_M] = time_Extrusion_M,
    [EXTRUSION_T] = time_Extrusion_T,
    [FRITURA]     = time_Fritura,
    [SAZON_P]     = time_Sazon,
    [SAZON_S]     = time_Sazon,
    [CALIDAD_G]   = time_Calidad_G,
    [CALIDAD_P]   = time_Calidad_P,
    [CALIDAD_S]   = time_Calidad_S
};

static const char *NOMBRES_ESTACION[NUM_ESTACIONES] = {
    [EXTRUSION_M] = "Extrusion Maiz",
    [EXTRUSION_T] = "Extrusion Trigo",
    [FRITURA]     = "Fritura",
    [SAZON_P]     = "Sazonado Picante",
    [SAZON_S]     = "Sazonado Suave",
    [CALIDAD_G]   = "Forma Peso Text.",
    [CALIDAD_P]   = "Calidad Picante",
    [CALIDAD_S]   = "Calidad Suave"
};

void normalizar_timespec(struct timespec *ts) {
    if (ts->tv_nsec >= NS_POR_SEGUNDO) {
        ts->tv_sec  += ts->tv_nsec / NS_POR_SEGUNDO;
        ts->tv_nsec  = ts->tv_nsec % NS_POR_SEGUNDO;
    }
}

int contar_cifras(int numero) {
    int cifras = 1;
    while (numero >= 10) {
        numero /= 10;
        cifras++;
    }
    return cifras;
}

void estaciones_init(estacion_t *estaciones) {
    for (int i = 0; i < NUM_ESTACIONES; i++) {
        estaciones[i].id          = i;
        estaciones[i].idx_entrada = 0;
        estaciones[i].idx_salida  = 0;
        estaciones[i].num_snacks  = 0;
        pthread_mutex_init(&estaciones[i].mutex, NULL);
        pthread_cond_init(&estaciones[i].cond_no_lleno, NULL);
        pthread_cond_init(&estaciones[i].cond_no_vacio, NULL);
    }
}

void hilos_init(pthread_t *hilos, cfg_hilo_t *configs) {
    // Tabla declarativa con los 11 hilos de la fábrica
    cfg_hilo_t tabla_configs[NUM_HILOS] = {
        { .funcion = hilo_productor, .destino = EXTRUSION_M }, // 0: ThProdM
        { .funcion = hilo_productor, .destino = EXTRUSION_T }, // 1: ThProdT
        { .funcion = hilo_paso_simple, .origen = EXTRUSION_M, .destino = FRITURA }, // 2: ThFritM
        { .funcion = hilo_paso_simple, .origen = EXTRUSION_T, .destino = FRITURA }, // 3: ThFritT
        { .funcion = hilo_sazonador, .origen = FRITURA, .destino = SAZON_P, .filtro_sabor = SABOR_PICANTE }, // 4: ThSazonP
        { .funcion = hilo_sazonador, .origen = FRITURA, .destino = SAZON_S, .filtro_sabor = SABOR_SUAVE }, // 5: ThSazonS
        { .funcion = hilo_calidad_g },  // 6: ThCalidadG
        { .funcion = hilo_calidad_ps }, // 7: ThCalidadPS
        { .funcion = hilo_consumidor_final, .origen = CALIDAD_P, .filtro_tipo = TIPO_MAIZ, .filtro_sabor = SABOR_PICANTE }, // 8: ThReady_MP
        { .funcion = hilo_consumidor_final, .origen = CALIDAD_S, .filtro_tipo = TIPO_MAIZ, .filtro_sabor = SABOR_SUAVE }, // 9: ThReady_MS
        { .funcion = hilo_consumidor_final, .origen = CALIDAD_S, .filtro_tipo = TIPO_TRIGO, .filtro_sabor = SABOR_SUAVE } // 10: ThReady_T
    };

    for (int i = 0; i < NUM_HILOS; i++) {
        configs[i] = tabla_configs[i];
        if (pthread_create(&hilos[i], NULL, configs[i].funcion, &configs[i]) != 0) {
            perror("Error al crear hilo");
            exit(EXIT_FAILURE);
        }
    }
}

void insertar_snack(estacion_t *estacion, snack_t *snack) {
    pthread_mutex_lock(&estacion->mutex);
    while (estacion->num_snacks == CAPACIDAD_ESTACION) {
        pthread_cond_wait(&estacion->cond_no_lleno, &estacion->mutex);
    }
    // Actualizar marca de tiempo de entrada a esta estación
    clock_gettime(CLOCK_MONOTONIC, &snack->tiempo_entrada);
    estacion->snacks[estacion->idx_entrada] = *snack;
    estacion->idx_entrada = (estacion->idx_entrada + 1) % CAPACIDAD_ESTACION;
    estacion->num_snacks++;
    pthread_cond_broadcast(&estacion->cond_no_vacio);
    pthread_mutex_unlock(&estacion->mutex);
}

snack_t extraer_snack(estacion_t *estacion, int filtro_tipo, int filtro_sabor) {
    pthread_mutex_lock(&estacion->mutex);

    while (1) {
        // 1. Esperar a que haya un snack en cabeza que cumpla el filtro
        while (estacion->num_snacks == 0 ||
              (filtro_tipo != -1 && (int)estacion->snacks[estacion->idx_salida].tipo != filtro_tipo) ||
              (filtro_sabor != -1 && (int)estacion->snacks[estacion->idx_salida].sabor != filtro_sabor)) {
            pthread_cond_wait(&estacion->cond_no_vacio, &estacion->mutex);
        }

        // 2. Calcular hasta cuándo debe quedarse en la estación
        struct timespec tiempo_objetivo = estacion->snacks[estacion->idx_salida].tiempo_entrada;
        tiempo_objetivo.tv_nsec += TIEMPOS_ESTACION[estacion->id];
        normalizar_timespec(&tiempo_objetivo);

        struct timespec tiempo_actual;
        clock_gettime(CLOCK_MONOTONIC, &tiempo_actual);

        // 3. Si ya cumplió el tiempo mínimo, salimos del bucle y lo extraemos
        if (tiempo_actual.tv_sec > tiempo_objetivo.tv_sec ||
           (tiempo_actual.tv_sec == tiempo_objetivo.tv_sec && tiempo_actual.tv_nsec >= tiempo_objetivo.tv_nsec)) {
            break;
        }

        // 4. Si aún le falta tiempo: soltamos el mutex para no bloquear entradas ni listado
        pthread_mutex_unlock(&estacion->mutex);
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &tiempo_objetivo, NULL);
        pthread_mutex_lock(&estacion->mutex);
    }

    snack_t snack = estacion->snacks[estacion->idx_salida];
    estacion->idx_salida = (estacion->idx_salida + 1) % CAPACIDAD_ESTACION;
    estacion->num_snacks--;

    pthread_cond_broadcast(&estacion->cond_no_lleno);
    // Despertar también a los demás consumidores de esta estación
    // por si el nuevo snack en cabeza sí es del otro sabor/tipo
    pthread_cond_broadcast(&estacion->cond_no_vacio);

    pthread_mutex_unlock(&estacion->mutex);
    return snack;
}

void *hilo_productor(void *arg) {
    cfg_hilo_t *cfg = (cfg_hilo_t *)arg;
    estacion_t *estacion = &estaciones[cfg->destino];

    tipo_snack_t tipo = (estacion->id == EXTRUSION_T) ? TIPO_TRIGO : TIPO_MAIZ;
    struct timespec periodo_ns = {0};
    periodo_ns.tv_nsec = (tipo == TIPO_TRIGO) ? timeT : timeM;
    normalizar_timespec(&periodo_ns);

    while (1) {
        snack_t snack;
        pthread_mutex_lock(&mutex_id);
        snack.id = siguiente_id_snack++;
        pthread_mutex_unlock(&mutex_id);

        snack.tipo = tipo;
        snack.sabor = (tipo == TIPO_TRIGO) ? SABOR_SUAVE : (rand() % 2 == 0 ? SABOR_SUAVE : SABOR_PICANTE);

        insertar_snack(estacion, &snack);

        pthread_mutex_lock(&mutex_producidos);
        total_snacks_producidos++;
        pthread_mutex_unlock(&mutex_producidos);

        nanosleep(&periodo_ns, NULL);
    }
}

void *hilo_paso_simple(void *arg) {
    cfg_hilo_t *cfg = (cfg_hilo_t *)arg;

    while (1) {
        snack_t snack = extraer_snack(&estaciones[cfg->origen], -1, -1);
        insertar_snack(&estaciones[cfg->destino], &snack);
    }
}

void *hilo_sazonador(void *arg) {
    cfg_hilo_t *cfg = (cfg_hilo_t *)arg;

    while (1) {
        snack_t snack = extraer_snack(&estaciones[cfg->origen], -1, cfg->filtro_sabor);
        insertar_snack(&estaciones[cfg->destino], &snack);

        // Notificar a ThCalidadG que hay un nuevo snack listo en alguna de las dos colas de sazonado
        pthread_mutex_lock(&mutex_salida_sazon);
        pthread_cond_signal(&cond_hay_sazonados);
        pthread_mutex_unlock(&mutex_salida_sazon);
    }
}

int obtener_num_snacks(estacion_t *estacion) {
    pthread_mutex_lock(&estacion->mutex);
    int cantidad = estacion->num_snacks;
    pthread_mutex_unlock(&estacion->mutex);
    return cantidad;
}

void *hilo_calidad_g(void *arg) {
    (void)arg;
    while (1) {
        // 1. Esperar de forma pasiva hasta que haya al menos un snack en SAZON_P o SAZON_S
        pthread_mutex_lock(&mutex_salida_sazon);
        while (obtener_num_snacks(&estaciones[SAZON_P]) == 0 &&
               obtener_num_snacks(&estaciones[SAZON_S]) == 0) {
            pthread_cond_wait(&cond_hay_sazonados, &mutex_salida_sazon);
        }
        pthread_mutex_unlock(&mutex_salida_sazon);

        // 2. Extraer de la estación (o estaciones) que tenga snacks disponibles
        if (obtener_num_snacks(&estaciones[SAZON_P]) > 0) {
            snack_t snack = extraer_snack(&estaciones[SAZON_P], -1, -1);
            insertar_snack(&estaciones[CALIDAD_G], &snack);
        }
        if (obtener_num_snacks(&estaciones[SAZON_S]) > 0) {
            snack_t snack = extraer_snack(&estaciones[SAZON_S], -1, -1);
            insertar_snack(&estaciones[CALIDAD_G], &snack);
        }
    }
}

void *hilo_calidad_ps(void *arg) {
    (void)arg;
    while (1) {
        snack_t snack = extraer_snack(&estaciones[CALIDAD_G], -1, -1);
        if (snack.sabor == SABOR_PICANTE) {
            insertar_snack(&estaciones[CALIDAD_P], &snack);
        } else {
            insertar_snack(&estaciones[CALIDAD_S], &snack);
        }
    }
}

void *hilo_consumidor_final(void *arg) {
    cfg_hilo_t *cfg = (cfg_hilo_t *)arg;
    while (1) {
        extraer_snack(&estaciones[cfg->origen], cfg->filtro_tipo, cfg->filtro_sabor);

        pthread_mutex_lock(&mutex_terminados);
        snacks_terminados[cfg->filtro_tipo + !cfg->filtro_sabor]++; // MP =  0, MS = 1, TS = 2
        pthread_mutex_unlock(&mutex_terminados);
    }
}

void listar_fabrica(estacion_t *estaciones) {
    char *salida = NULL;
    size_t tam = 0;
    FILE *stream = open_memstream(&salida, &tam);
    if (!stream) return;

    // Consultar ancho actual de la terminal (fallback a 80 columnas)
    struct winsize ws;
    int ancho_consola = (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_col > 0) ? ws.ws_col : 80;

    int ancho_cap = contar_cifras(CAPACIDAD_ESTACION);
    // "[%-16s] (%*d/%d): " -> 1 + 16 + 3 + ancho_cap + 1 + ancho_cap + 3 = 27 + 2 * ancho_cap
    int sangria = 24 + 2 * ancho_cap;

    fprintf(stream, "================ ESTADO DE LA FÁBRICA ================\n");

    for (int i = 0; i < NUM_ESTACIONES; i++) {
        pthread_mutex_lock(&estaciones[i].mutex);

        bool llena = (estaciones[i].num_snacks == CAPACIDAD_ESTACION);
        const char *color_ini = llena ? "\033[41m" : "";
        const char *color_fin = llena ? "\033[0m"  : "";

        fprintf(stream, "[%-16s] (%s%*d/%d%s): ",
                NOMBRES_ESTACION[estaciones[i].id], color_ini, ancho_cap, estaciones[i].num_snacks, CAPACIDAD_ESTACION, color_fin);

        int col_actual = sangria;

        if (estaciones[i].num_snacks != 0) {
            for (int j = 0; j < estaciones[i].num_snacks; j++) {
                int idx = (estaciones[i].idx_salida + j) % CAPACIDAD_ESTACION;
                snack_t snack = estaciones[i].snacks[idx];

                // Ancho visible real en consola (sin contar secuencias de escape ANSI)
                int ancho_ficha = 7 + contar_cifras(snack.id); // "[id:M-S] "

                if (j > 0 && col_actual + ancho_ficha > ancho_consola) {
                    fprintf(stream, "\n%*s", sangria, "");
                    col_actual = sangria;
                }

                fprintf(stream, "[%d:%s-%s] ",
                        snack.id,
                        (snack.tipo == TIPO_MAIZ) ? "\033[93mM\033[0m" : "\033[33mT\033[0m",
                        (snack.sabor == SABOR_SUAVE) ? "\033[96mS\033[0m" : "\033[31mP\033[0m");

                col_actual += ancho_ficha;
            }
        }
        fprintf(stream, "\n");
        pthread_mutex_unlock(&estaciones[i].mutex);
    }

    pthread_mutex_lock(&mutex_producidos);
    int total_producidos = total_snacks_producidos;
    pthread_mutex_unlock(&mutex_producidos);

    pthread_mutex_lock(&mutex_terminados);
    int mp = snacks_terminados[0];
    int ms = snacks_terminados[1];
    int ts = snacks_terminados[2];
    pthread_mutex_unlock(&mutex_terminados);

    int total_terminados = mp + ms + ts;

    fprintf(stream,
            "------------------------------------------------------\n"
            "TOTAL EN FÁBRICA: %d | FABRICADOS: %d (MP:%d | MS:%d | TS:%d)\n"
            "======================================================",
            total_producidos - total_terminados, total_terminados, mp, ms, ts);

    fclose(stream);
    printf("\n%s\n", salida);
    free(salida);
}