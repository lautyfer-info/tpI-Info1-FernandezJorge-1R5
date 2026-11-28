// URL del repositorio: https://github.com/lautyfer-info/tpI-Info1-FernandezJorge-1R5.git

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>
#include <unistd.h>
#include <curl/curl.h>

#define MAX_TOKEN 128
#define MAX_URL 1024
#define MAX_TEXTO 512

struct memory {
    char *response;
    size_t size;
};

static size_t cb(char *data, size_t size, size_t nmemb, void *clientp) {
    size_t realsize = size * nmemb;
    struct memory *mem = (struct memory *)clientp;

    char *ptr = realloc(mem->response, mem->size + realsize + 1);
    if (!ptr)
        return 0;

    mem->response = ptr;
    memcpy(&(mem->response[mem->size]), data, realsize);
    mem->size += realsize;
    mem->response[mem->size] = 0;

    return realsize;
}
int leer_token(const char *ruta_archivo, char *token, size_t max_len) {
    FILE *archivo = fopen(ruta_archivo, "r");
    if (!archivo) {
        return 0;
    }
    if (!fgets(token, max_len, archivo)) {
        fclose(archivo);
        return 0;
    }
    token[strcspn(token, "\r\n")] = '\0';
    fclose(archivo);
    return strlen(token) > 0;
}
int consultar_api(const char *url, struct memory *chunk) {
    CURL *curl = curl_easy_init();
    if (!curl)
        return 0;

    chunk->response = NULL;
    chunk->size = 0;

    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, (void *)chunk);

    CURLcode res = curl_easy_perform(curl);
    curl_easy_cleanup(curl);

    if (res != CURLE_OK) {
        printf("Error en libcurl: %d\n", res);
        free(chunk->response);
        chunk->response = NULL;
        return 0;
    }
    return 1;
}
int extraer_entero(const char *json, const char *clave, long long *destino) {
    const char *pos = strstr(json, clave);
    if (!pos)
        return 0;

    pos += strlen(clave);
    while (*pos == ' ' || *pos == ':') {
        pos++;
    }
    *destino = strtoll(pos, NULL, 10);
    return 1;
}

int extraer_texto(const char *json, const char *clave, char *destino, size_t max_len) {
    const char *pos = strstr(json, clave);
    if (!pos)
        return 0;

    pos += strlen(clave);
    while (*pos && *pos != '"') {
        pos++;
    }
    if (*pos != '"')
        return 0;
    pos++;

    size_t i = 0;
    while (*pos && *pos != '"' && i < max_len - 1) {
        if (*pos == '\\' && *(pos + 1) != '\0') {
            pos++;
        }
        destino[i++] = *pos++;
    }
    destino[i] = '\0';
    return 1;
}

int contiene_palabra(const char *frase, const char *palabra) {
    char copia[MAX_TEXTO];
    size_t i;
    for (i = 0; frase[i] && i < MAX_TEXTO - 1; i++) {
        copia[i] = (char)tolower((unsigned char)frase[i]);
    }
    copia[i] = '\0';
    return strstr(copia, palabra) != NULL;
}

void registrar_historial(long long fecha_unix, const char *nombre, const char *mensaje) {
    FILE *log = fopen("historial.txt", "a");
    if (!log) {
        printf("No se pudo abrir historial.txt\n");
        return;
    }
    fprintf(log, "[%lld] %s: %s\n", fecha_unix, nombre, mensaje);
    fclose(log);
}

void enviar_mensaje(const char *token, long long chat_id, const char *texto_respuesta) {
    CURL *curl = curl_easy_init();
    if (!curl)
        return;

    char *texto_codificado = curl_easy_escape(curl, texto_respuesta, 0);
    if (!texto_codificado) {
        curl_easy_cleanup(curl);
        return;
    }

    char url[MAX_URL];
    snprintf(url, sizeof(url),
             "https://api.telegram.org/bot%s/sendMessage?chat_id=%lld&text=%s",
             token, chat_id, texto_codificado);

    curl_free(texto_codificado);
    curl_easy_cleanup(curl);

    struct memory respuesta_envio = {0};
    if (consultar_api(url, &respuesta_envio) && respuesta_envio.response != NULL) {
        long long fecha_envio = (long long)time(NULL);
        extraer_entero(respuesta_envio.response, "\"date\":", &fecha_envio);
        registrar_historial(fecha_envio, "Bot", texto_respuesta);
        free(respuesta_envio.response);
    }
}

int main(int argc, char *argv[]) {
    if (argc < 2) {
        printf("Error: Debe indicar el nombre o ruta del archivo con el token.\n");
        printf("Uso: %s <archivo_token>\n", argv[0]);
        return 1;
    }

    char token[MAX_TOKEN];
    if (!leer_token(argv[1], token, sizeof(token))) {
        printf("Error: No se pudo leer el token desde '%s'.\n", argv[1]);
        return 1;
    }

    printf("Bot iniciado. Esperando mensajes (Ctrl+C para detener)...\n");

    long long offset = 0;

    while (1) {
        char url[MAX_URL];
        if (offset > 0) {
            snprintf(url, sizeof(url),
                     "https://api.telegram.org/bot%s/getUpdates?offset=%lld",
                     token, offset);
        } else {
            snprintf(url, sizeof(url),
                     "https://api.telegram.org/bot%s/getUpdates",
                     token);
        }

        struct memory chunk = {0};
        if (consultar_api(url, &chunk) && chunk.response != NULL) {
            long long update_id = 0;

            if (extraer_entero(chunk.response, "\"update_id\":", &update_id)) {
                offset = update_id + 1;

                const char *ptr_chat = strstr(chunk.response, "\"chat\":");
                long long chat_id = 0;
                long long fecha = 0;
                char nombre[128] = "Usuario";
                char texto_recibido[MAX_TEXTO] = "";

                if (ptr_chat) {
                    extraer_entero(ptr_chat, "\"id\":", &chat_id);
                    extraer_texto(ptr_chat, "\"first_name\":", nombre, sizeof(nombre));
                }
                extraer_entero(chunk.response, "\"date\":", &fecha);

                if (extraer_texto(chunk.response, "\"text\":", texto_recibido, sizeof(texto_recibido))) {
                    printf("Mensaje recibido de %s: %s\n", nombre, texto_recibido);
                    registrar_historial(fecha, nombre, texto_recibido);
                    char respuesta[MAX_TEXTO];
                    if (contiene_palabra(texto_recibido, "hola")) {
                        snprintf(respuesta, sizeof(respuesta), "Hola, %s", nombre);
                        enviar_mensaje(token, chat_id, respuesta);
                    } else if (contiene_palabra(texto_recibido, "chau") ||
                               contiene_palabra(texto_recibido, "chao")) {
                        snprintf(respuesta, sizeof(respuesta), "Chau, %s", nombre);
                        enviar_mensaje(token, chat_id, respuesta);
                    }
                }
            }
            free(chunk.response);
        }

        sleep(2);
    }
    return 0;
}