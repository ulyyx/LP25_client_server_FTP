#include <stdio.h>
#include "transfer.h"

int chunk_file(const char *path, chunk_callback callback, void *context) {
    unsigned char buffer[CHUNK_SIZE];
    FILE *file;
    size_t bytes_read;

    if (path == NULL || callback == NULL) {
        fprintf(stderr, "Erreur : argument invalide\n");
        return -1;
    }

    file = fopen(path, "rb");
    if (file == NULL) {
        fprintf(stderr, "Erreur : impossible d'ouvrir le fichier\n");
        return -1;
    }

    while ((bytes_read = fread(buffer, 1, sizeof(buffer), file)) > 0) {
        if (callback(buffer, bytes_read, context) != 0) {
            fprintf(stderr, "Erreur : traitement du chunk impossible\n");
            fclose(file);
            return -1;
        }
    }

    if (ferror(file)) {
        fprintf(stderr, "Erreur : lecture du fichier impossible\n");
        fclose(file);
        return -1;
    }

    if (fclose(file) != 0) {
        fprintf(stderr, "Erreur : fermeture du fichier impossible\n");
        return -1;
    }
    return 0;
}
