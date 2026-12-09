#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#define NUM_BYTES 256
#define MAX_CODIGO 256
#define MAX_NOMBRE 256
#define ARCHIVO_DAT "codificacion.dat"
#define ARCHIVO_FREC "frecuencias.txt"
#define ARCHIVO_DAT_2 "codificacion2.dat"
#define ARCHIVO_FREC_2 "frecuencias2.txt"
#define ARCHIVO_NIVEL_1 "nivel1_recuperado.dat"
#define ARCHIVO_FINAL "original_recuperado.bin"

typedef struct Nodo {
    int simbolo;
    unsigned long frecuencia;
    int orden;
    struct Nodo *izq;
    struct Nodo *der;
} Nodo;

typedef struct {
    Nodo *elementos[NUM_BYTES];
    int tamano;
} ColaPrioridad;

typedef struct {
    char codigo[NUM_BYTES][MAX_CODIGO];
} TablaCodigos;

typedef struct {
    FILE *archivo;
    unsigned char buffer;
    int bits;
} EscritorBits;

typedef struct {
    unsigned long bytes_entrada;
    unsigned long bytes_dat;
    unsigned long bytes_frec;
    double segundos;
} Estadisticas;

int es_menor(const Nodo *a, const Nodo *b)
{
    if (a->frecuencia != b->frecuencia)
        return a->frecuencia < b->frecuencia;
    return a->orden < b->orden;
}

void cola_iniciar(ColaPrioridad *cola)
{
    cola->tamano = 0;
}

void cola_insertar(ColaPrioridad *cola, Nodo *nodo)
{
    int i = cola->tamano++;

    while (i > 0 && es_menor(nodo, cola->elementos[(i - 1) / 2])) {
        cola->elementos[i] = cola->elementos[(i - 1) / 2];
        i = (i - 1) / 2;
    }
    cola->elementos[i] = nodo;
}

Nodo *cola_extraer(ColaPrioridad *cola)
{
    Nodo *minimo = cola->elementos[0];
    Nodo *ultimo = cola->elementos[--cola->tamano];
    int i = 0;
    int hijo = 1;

    while (hijo < cola->tamano) {
        if (hijo + 1 < cola->tamano &&
            es_menor(cola->elementos[hijo + 1], cola->elementos[hijo]))
            hijo++;
        if (!es_menor(cola->elementos[hijo], ultimo))
            break;
        cola->elementos[i] = cola->elementos[hijo];
        i = hijo;
        hijo = 2 * i + 1;
    }
    cola->elementos[i] = ultimo;
    return minimo;
}

Nodo *crear_nodo(int simbolo, unsigned long frecuencia, int orden,
                 Nodo *izq, Nodo *der)
{
    Nodo *nodo = (Nodo *)malloc(sizeof(Nodo));

    if (nodo == NULL) {
        printf("Error: memoria insuficiente.\n");
        exit(1);
    }
    nodo->simbolo = simbolo;
    nodo->frecuencia = frecuencia;
    nodo->orden = orden;
    nodo->izq = izq;
    nodo->der = der;
    return nodo;
}

Nodo *construir_arbol(const unsigned long frecuencias[NUM_BYTES])
{
    ColaPrioridad cola;
    Nodo *izq;
    Nodo *der;
    int i;
    int orden = NUM_BYTES;

    cola_iniciar(&cola);
    for (i = 0; i < NUM_BYTES; i++) {
        if (frecuencias[i] > 0)
            cola_insertar(&cola, crear_nodo(i, frecuencias[i], i, NULL, NULL));
    }
    if (cola.tamano == 0)
        return NULL;
    while (cola.tamano > 1) {
        izq = cola_extraer(&cola);
        der = cola_extraer(&cola);
        cola_insertar(&cola, crear_nodo(-1, izq->frecuencia + der->frecuencia,
                                        orden++, izq, der));
    }
    return cola_extraer(&cola);
}

void generar_codigos(const Nodo *nodo, char *camino, int nivel,
                     TablaCodigos *tabla)
{
    int i;

    if (nodo->izq == NULL) {
        if (nivel == 0) {
            camino[0] = '0';
            nivel = 1;
        }
        for (i = 0; i < nivel; i++)
            tabla->codigo[nodo->simbolo][i] = camino[i];
        tabla->codigo[nodo->simbolo][nivel] = '\0';
        return;
    }
    camino[nivel] = '0';
    generar_codigos(nodo->izq, camino, nivel + 1, tabla);
    camino[nivel] = '1';
    generar_codigos(nodo->der, camino, nivel + 1, tabla);
}

void liberar_arbol(Nodo *nodo)
{
    if (nodo == NULL)
        return;
    liberar_arbol(nodo->izq);
    liberar_arbol(nodo->der);
    free(nodo);
}

unsigned long contar_frecuencias(FILE *entrada,
                                 unsigned long frecuencias[NUM_BYTES]) //archivo frecuencia.txt
{
    unsigned long total = 0;
    int i;
    int c;

    for (i = 0; i < NUM_BYTES; i++)
        frecuencias[i] = 0;
    while ((c = fgetc(entrada)) != EOF) {
        frecuencias[c]++;
        total++;
    }
    return total;
}

int guardar_frecuencias(const char *nombre,
                        const unsigned long frecuencias[NUM_BYTES])
{
    FILE *archivo = fopen(nombre, "w");
    unsigned long total = 0;
    int i;

    if (archivo == NULL)
        return 0;
    fprintf(archivo, "Byte   Frecuencia\n");
    for (i = 0; i < NUM_BYTES; i++) {
        if (frecuencias[i] > 0) {
            fprintf(archivo, "%-6d %lu\n", i, frecuencias[i]);
            total += frecuencias[i];
        }
    }
    fprintf(archivo, "Total  %lu\n", total);
    fclose(archivo);
    return 1;
}

int leer_frecuencias(const char *nombre,
                     unsigned long frecuencias[NUM_BYTES],
                     unsigned long *total)
{
    FILE *archivo = fopen(nombre, "r");
    char linea[128];
    unsigned long cantidad;
    int byte;
    int i;

    for (i = 0; i < NUM_BYTES; i++)
        frecuencias[i] = 0;
    *total = 0;
    if (archivo == NULL)
        return 0;
    if (fgets(linea, sizeof(linea), archivo) == NULL) {
        fclose(archivo);
        return 0;
    }
    while (fscanf(archivo, "%d %lu", &byte, &cantidad) == 2) {
        if (byte < 0 || byte >= NUM_BYTES) {
            fclose(archivo);
            return 0;
        }
        frecuencias[byte] = cantidad;
        *total += cantidad;
    }
    fclose(archivo);
    return 1;
}

void escritor_iniciar(EscritorBits *escritor, FILE *archivo) //recorre a la izq
{
    escritor->archivo = archivo;
    escritor->buffer = 0;
    escritor->bits = 0;
}

void escribir_bit(EscritorBits *escritor, int bit)
{
    escritor->buffer = (unsigned char)((escritor->buffer << 1) | bit);
    escritor->bits++;
    if (escritor->bits == 8) {
        fputc(escritor->buffer, escritor->archivo);
        escritor->buffer = 0;
        escritor->bits = 0;
    }
}

void escribir_codigo(EscritorBits *escritor, const char *codigo)
{
    int i;

    for (i = 0; codigo[i] != '\0'; i++)
        escribir_bit(escritor, codigo[i] - '0');
}

void cerrar_escritor(EscritorBits *escritor)
{
    if (escritor->bits > 0) {
        escritor->buffer = (unsigned char)(escritor->buffer << (8 - escritor->bits));
        fputc(escritor->buffer, escritor->archivo);
        escritor->buffer = 0;
        escritor->bits = 0;
    }
}

double porcentaje_ahorro(unsigned long original, unsigned long codificado) //mide si baja o sube de peso
{
    if (original == 0)
        return 0.0;
    return 100.0 * (1.0 - (double)codificado / (double)original);
}

unsigned long tamano_archivo(const char *nombre)
{
    FILE *archivo = fopen(nombre, "rb");
    long tamano;

    if (archivo == NULL)
        return 0;
    fseek(archivo, 0, SEEK_END);
    tamano = ftell(archivo);
    fclose(archivo);
    return tamano < 0 ? 0 : (unsigned long)tamano;
}

int archivos_iguales(const char *nombre_a, const char *nombre_b)
{
    FILE *a = fopen(nombre_a, "rb");
    FILE *b = fopen(nombre_b, "rb");
    int byte_a;
    int byte_b;
    int iguales = 1;

    if (a == NULL || b == NULL) {
        if (a != NULL)
            fclose(a);
        if (b != NULL)
            fclose(b);
        return 0;
    }
    do {
        byte_a = fgetc(a);
        byte_b = fgetc(b);
        if (byte_a != byte_b)
            iguales = 0;
    } while (iguales && byte_a != EOF);
    iguales = iguales && !ferror(a) && !ferror(b);
    fclose(a);
    fclose(b);
    return iguales;
}

int mismo_nombre(const char *a, const char *b)
{
    while (*a != '\0' && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
}

int es_nombre_reservado(const char *nombre)
{
    return mismo_nombre(nombre, ARCHIVO_DAT) ||
           mismo_nombre(nombre, ARCHIVO_FREC) ||
           mismo_nombre(nombre, ARCHIVO_DAT_2) ||
           mismo_nombre(nombre, ARCHIVO_FREC_2) ||
           mismo_nombre(nombre, ARCHIVO_NIVEL_1) ||
           mismo_nombre(nombre, ARCHIVO_FINAL);
}

int codificar_archivo(const char *entrada, const char *salida_dat,
                      const char *salida_frec, Estadisticas *est)
{
    unsigned long frecuencias[NUM_BYTES];
    unsigned long total;
    char camino[MAX_CODIGO];
    clock_t inicio = clock();
    FILE *origen;
    FILE *destino;
    TablaCodigos *tabla;
    Nodo *raiz;
    EscritorBits escritor;
    int c;

    origen = fopen(entrada, "rb");
    if (origen == NULL) {
        printf("No se pudo abrir el archivo '%s'.\n", entrada);
        return 0;
    }
    total = contar_frecuencias(origen, frecuencias);
    if (!guardar_frecuencias(salida_frec, frecuencias)) {
        printf("No se pudo crear el archivo '%s'.\n", salida_frec);
        fclose(origen);
        return 0;
    }
    destino = fopen(salida_dat, "wb");
    if (destino == NULL) {
        printf("No se pudo crear el archivo '%s'.\n", salida_dat);
        fclose(origen);
        return 0;
    }
    tabla = (TablaCodigos *)malloc(sizeof(TablaCodigos));
    if (tabla == NULL) {
        printf("Error: memoria insuficiente.\n");
        exit(1);
    }
    raiz = construir_arbol(frecuencias);
    if (raiz != NULL)
        generar_codigos(raiz, camino, 0, tabla);
    rewind(origen);
    escritor_iniciar(&escritor, destino);
    while ((c = fgetc(origen)) != EOF)
        escribir_codigo(&escritor, tabla->codigo[c]);
    cerrar_escritor(&escritor);
    fclose(origen);
    fclose(destino);
    est->bytes_entrada = total;
    liberar_arbol(raiz);
    free(tabla);
    est->segundos = (double)(clock() - inicio) / CLOCKS_PER_SEC;
    est->bytes_dat = tamano_archivo(salida_dat);
    est->bytes_frec = tamano_archivo(salida_frec);
    return 1;
}

unsigned long recorrer_arbol(FILE *dat, FILE *destino, const Nodo *raiz,
                             unsigned long total)
{
    const Nodo *actual = raiz;
    unsigned long escritos = 0;
    int byte;
    int bit;

    if (raiz->izq == NULL) {
        while (escritos < total) {
            fputc(raiz->simbolo, destino);
            escritos++;
        }
        return escritos;
    }
    while (escritos < total && (byte = fgetc(dat)) != EOF) {
        for (bit = 7; bit >= 0 && escritos < total; bit--) {
            actual = ((byte >> bit) & 1) ? actual->der : actual->izq;
            if (actual->izq == NULL) {
                fputc(actual->simbolo, destino);
                escritos++;
                actual = raiz;
            }
        }
    }
    return escritos;
}

int decodificar_archivo(const char *entrada_dat, const char *entrada_frec,
                        const char *salida, double *segundos)
{
    unsigned long frecuencias[NUM_BYTES];
    unsigned long total;
    unsigned long escritos = 0;
    clock_t inicio = clock();
    FILE *dat;
    FILE *destino;
    Nodo *raiz;

    if (!leer_frecuencias(entrada_frec, frecuencias, &total)) {
        printf("No se pudo leer la tabla de frecuencias '%s'.\n", entrada_frec);
        return 0;
    }
    dat = fopen(entrada_dat, "rb");
    if (dat == NULL) {
        printf("No se pudo abrir el archivo '%s'.\n", entrada_dat);
        return 0;
    }
    destino = fopen(salida, "wb");
    if (destino == NULL) {
        printf("No se pudo crear el archivo '%s'.\n", salida);
        fclose(dat);
        return 0;
    }
    raiz = construir_arbol(frecuencias);
    if (raiz != NULL)
        escritos = recorrer_arbol(dat, destino, raiz, total);
    fclose(dat);
    fclose(destino);
    liberar_arbol(raiz);
    *segundos = (double)(clock() - inicio) / CLOCKS_PER_SEC;
    if (escritos != total) {
        printf("El archivo codificado esta incompleto o no coincide con la tabla.\n");
        return 0;
    }
    return 1;
}

int leer_texto(const char *mensaje, const char *defecto, char *destino, int tam)
{
    int i = 0;

    printf("%s", mensaje);
    if (fgets(destino, tam, stdin) == NULL) {
        destino[0] = '\0';
        return 0;
    }
    while (destino[i] != '\0' && destino[i] != '\n' && destino[i] != '\r')
        i++;
    destino[i] = '\0';
    if (i == 0 && defecto != NULL) {
        while (defecto[i] != '\0' && i < tam - 1) {
            destino[i] = defecto[i];
            i++;
        }
        destino[i] = '\0';
    }
    return 1;
}

int leer_opcion(void)
{
    char texto[MAX_NOMBRE];

    if (!leer_texto("Seleccione una opcion: ", NULL, texto, MAX_NOMBRE))
        return 4;
    return atoi(texto);
}

void mostrar_menu(void)
{
    printf("\n=== CODIFICADOR DE HUFFMAN ===\n");
    printf("1. Codificar un archivo\n");
    printf("2. Decodificar un archivo\n");
    printf("3. Prueba completa (2 codificaciones y 2 decodificaciones)\n");
    printf("4. Salir\n");
}

void mostrar_estadisticas(const char *entrada, const char *dat,
                          const char *frec, const Estadisticas *est)
{
    printf("\n--- Resultado de la codificacion ---\n");
    printf("Archivo original          : %s\n", entrada);
    printf("Tamano original           : %lu bytes\n", est->bytes_entrada);
    printf("%-26s: %lu bytes\n", dat, est->bytes_dat);
    printf("%-26s: %lu bytes\n", frec, est->bytes_frec);
    if (est->bytes_entrada > 0)
        printf("Compresion (solo .dat)    : %.2f %%\n",
               porcentaje_ahorro(est->bytes_entrada, est->bytes_dat));
    printf("Tiempo de codificacion    : %.6f s\n", est->segundos);
}

void mostrar_decodificacion(const char *salida, double segundos)
{
    printf("\n--- Resultado de la decodificacion ---\n");
    printf("Archivo recuperado        : %s\n", salida);
    printf("Tamano recuperado         : %lu bytes\n", tamano_archivo(salida));
    printf("Tiempo de decodificacion  : %.6f s\n", segundos);
}

void opcion_codificar(void)
{
    char nombre[MAX_NOMBRE];
    Estadisticas est;

    leer_texto("Archivo a codificar: ", NULL, nombre, MAX_NOMBRE);
    if (es_nombre_reservado(nombre)) {
        printf("Cambie el nombre del archivo: coincide con un archivo de salida.\n");
        return;
    }
    if (codificar_archivo(nombre, ARCHIVO_DAT, ARCHIVO_FREC, &est))
        mostrar_estadisticas(nombre, ARCHIVO_DAT, ARCHIVO_FREC, &est);
}

void opcion_decodificar(void)
{
    char dat[MAX_NOMBRE];
    char frec[MAX_NOMBRE];
    char salida[MAX_NOMBRE];
    double segundos;

    leer_texto("Archivo codificado [codificacion.dat]: ", ARCHIVO_DAT, dat,
               MAX_NOMBRE);
    leer_texto("Tabla de frecuencias [frecuencias.txt]: ", ARCHIVO_FREC, frec,
               MAX_NOMBRE);
    leer_texto("Archivo de salida [decodificado.bin]: ", "decodificado.bin",
               salida, MAX_NOMBRE);
    if (mismo_nombre(salida, dat) || mismo_nombre(salida, frec)) {
        printf("El archivo de salida no puede llamarse igual que una entrada.\n");
        return;
    }
    if (decodificar_archivo(dat, frec, salida, &segundos))
        mostrar_decodificacion(salida, segundos);
}

void opcion_prueba_completa(void)
{
    char nombre[MAX_NOMBRE];
    Estadisticas primera;
    Estadisticas segunda;
    double seg_nivel_2;
    double seg_nivel_1;

    leer_texto("Archivo para la prueba completa: ", NULL, nombre, MAX_NOMBRE);
    if (es_nombre_reservado(nombre)) {
        printf("Cambie el nombre del archivo: coincide con un archivo de salida.\n");
        return;
    }
    printf("\n[1/4] Primera codificacion\n");
    if (!codificar_archivo(nombre, ARCHIVO_DAT, ARCHIVO_FREC, &primera))
        return;
    mostrar_estadisticas(nombre, ARCHIVO_DAT, ARCHIVO_FREC, &primera);
    printf("\n[2/4] Segunda codificacion (sobre %s)\n", ARCHIVO_DAT);
    if (!codificar_archivo(ARCHIVO_DAT, ARCHIVO_DAT_2, ARCHIVO_FREC_2, &segunda))
        return;
    mostrar_estadisticas(ARCHIVO_DAT, ARCHIVO_DAT_2, ARCHIVO_FREC_2, &segunda);
    printf("\n[3/4] Primera decodificacion (nivel 2)\n");
    if (!decodificar_archivo(ARCHIVO_DAT_2, ARCHIVO_FREC_2, ARCHIVO_NIVEL_1,
                             &seg_nivel_2))
        return;
    mostrar_decodificacion(ARCHIVO_NIVEL_1, seg_nivel_2);
    printf("\n[4/4] Segunda decodificacion (nivel 1)\n");
    if (!decodificar_archivo(ARCHIVO_NIVEL_1, ARCHIVO_FREC, ARCHIVO_FINAL,
                             &seg_nivel_1))
        return;
    mostrar_decodificacion(ARCHIVO_FINAL, seg_nivel_1);
    printf("\n--- Comparacion de tamanos ---\n");
    printf("Original            : %lu bytes\n", primera.bytes_entrada);
    printf("Primera codificacion: %lu bytes\n", primera.bytes_dat);
    printf("Segunda codificacion: %lu bytes\n", segunda.bytes_dat);
    if (primera.bytes_dat > 0)
        printf("Ahorro adicional sobre la primera codificacion: %.2f %%\n",
               porcentaje_ahorro(primera.bytes_dat, segunda.bytes_dat));
    if (primera.bytes_entrada > 0)
        printf("Ahorro total respecto al original: %.2f %%\n",
               porcentaje_ahorro(primera.bytes_entrada, segunda.bytes_dat));
    printf("Verificacion        : %s\n",
           archivos_iguales(nombre, ARCHIVO_FINAL) ?
           "IDENTICO al original" : "DIFERENTE del original");
}

int main(void)
{
    int opcion;

    do {
        mostrar_menu();
        opcion = leer_opcion();
        if (opcion == 1)
            opcion_codificar();
        else if (opcion == 2)
            opcion_decodificar();
        else if (opcion == 3)
            opcion_prueba_completa();
        else if (opcion != 4)
            printf("Opcion no valida.\n");
    } while (opcion != 4);
    return 0;
}