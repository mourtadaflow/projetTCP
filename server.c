/**
 * server.c - Serveur de transfert de fichiers TCP
 * 
 * Fonctionnalités :
 * - GET:filename     : Téléchargement d'un fichier par le client
 * - WRITE:filename:size:number : Téléversement d'un fichier par le client
 * - LIST             : Liste des fichiers disponibles
 * - Gestion de plusieurs clients simultanés avec select()
 */

#include "common.h"
#include <dirent.h>
#include <sys/stat.h>

// Structure pour gérer un client
typedef struct {
    SOCKET socket;
    int active;
    char current_file[MAX_FILENAME];
    long file_size;
    int packets_remaining;
    unsigned char *file_buffer;
    long buffer_offset;
} ClientInfo;

// Tableau des clients connectés
ClientInfo clients[MAX_CLIENTS];

/**
 * Initialise le tableau des clients
 */
void init_clients() {
    for (int i = 0; i < MAX_CLIENTS; i++) {
        clients[i].socket = INVALID_SOCKET;
        clients[i].active = 0;
        clients[i].file_buffer = NULL;
    }
}

/**
 * Trouve un slot libre pour un nouveau client
 * @return Index du slot ou -1 si aucun disponible
 */
int find_free_slot() {
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (!clients[i].active) {
            return i;
        }
    }
    return -1;
}

/**
 * Libère les ressources d'un client
 * @param index Index du client dans le tableau
 */
void free_client(int index) {
    if (clients[index].socket != INVALID_SOCKET) {
        CLOSE_SOCKET(clients[index].socket);
    }
    if (clients[index].file_buffer != NULL) {
        free(clients[index].file_buffer);
        clients[index].file_buffer = NULL;
    }
    clients[index].socket = INVALID_SOCKET;
    clients[index].active = 0;
}

/**
 * Vérifie si un fichier existe
 * @param filename Nom du fichier
 * @return 1 si existe, 0 sinon
 */
int file_exists(const char *filename) {
    FILE *f = fopen(filename, "rb");
    if (f) {
        fclose(f);
        return 1;
    }
    return 0;
}

/**
 * Obtient la taille d'un fichier
 * @param filename Nom du fichier
 * @return Taille en octets ou -1 si erreur
 */
long get_file_size(const char *filename) {
    FILE *f = fopen(filename, "rb");
    if (!f) return -1;
    
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fclose(f);
    return size;
}

/**
 * Envoie la liste des fichiers au client
 * @param client_socket Socket du client
 */
void send_file_list(SOCKET client_socket) {
    DIR *dir;
    struct dirent *entry;
    char list_buffer[4096] = "FILES:";
    
    dir = opendir(".");
    if (dir == NULL) {
        send(client_socket, "ERROR:Cannot read directory", 28, 0);
        return;
    }
    
    while ((entry = readdir(dir)) != NULL) {
        // Ignore les répertoires . et ..
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
            continue;
        }
        
        // Vérifie si c'est un fichier (pas un dossier)
        struct stat st;
        if (stat(entry->d_name, &st) == 0 && S_ISREG(st.st_mode)) {
            if (strlen(list_buffer) + strlen(entry->d_name) + 2 < sizeof(list_buffer)) {
                strcat(list_buffer, entry->d_name);
                strcat(list_buffer, ";");
            }
        }
    }
    closedir(dir);
    
    send(client_socket, list_buffer, (int)strlen(list_buffer), 0);
    printf("[INFO] Liste des fichiers envoyee au client\n");
}

/**
 * Traite une requête GET (téléchargement)
 * @param client_socket Socket du client
 * @param filename Nom du fichier demandé
 */
void handle_get(SOCKET client_socket, const char *filename) {
    char response[BUFFER_SIZE];
    
    printf("[GET] Demande de telechargement: %s\n", filename);
    
    // Vérifie si le fichier existe
    if (!file_exists(filename)) {
        snprintf(response, sizeof(response), "ERROR:File not found");
        send(client_socket, response, (int)strlen(response), 0);
        printf("[ERROR] Fichier non trouve: %s\n", filename);
        return;
    }
    
    // Obtient la taille du fichier
    long file_size = get_file_size(filename);
    if (file_size < 0) {
        snprintf(response, sizeof(response), "ERROR:Cannot read file");
        send(client_socket, response, (int)strlen(response), 0);
        return;
    }
    
    int num_packets = calculate_packets(file_size);
    
    // Alloue la mémoire pour le fichier
    unsigned char *file_buffer = (unsigned char *)calloc(file_size, sizeof(unsigned char));
    if (file_buffer == NULL) {
        snprintf(response, sizeof(response), "ERROR:Memory allocation failed");
        send(client_socket, response, (int)strlen(response), 0);
        return;
    }
    
    // Lit le fichier en mémoire
    FILE *f = fopen(filename, "rb");
    if (!f) {
        free(file_buffer);
        snprintf(response, sizeof(response), "ERROR:Cannot open file");
        send(client_socket, response, (int)strlen(response), 0);
        return;
    }
    
    size_t bytes_read = fread(file_buffer, 1, file_size, f);
    fclose(f);
    
    if ((long)bytes_read != file_size) {
        free(file_buffer);
        snprintf(response, sizeof(response), "ERROR:Read error");
        send(client_socket, response, (int)strlen(response), 0);
        return;
    }
    
    // Envoie la réponse OK avec taille et nombre de paquets
    snprintf(response, sizeof(response), "OK:%ld:%d", file_size, num_packets);
    send(client_socket, response, (int)strlen(response), 0);
    printf("[INFO] Envoi: %s (%ld octets, %d paquets)\n", filename, file_size, num_packets);
    
    // Petit délai pour que le client reçoive la réponse
    #ifdef _WIN32
        Sleep(100);
    #else
        usleep(100000);
    #endif
    
    // Envoie les paquets dans une boucle for
    unsigned char *ptr = file_buffer;
    long remaining = file_size;
    
    for (int i = 0; i < num_packets; i++) {
        int packet_size = (remaining > PACKET_SIZE) ? PACKET_SIZE : (int)remaining;
        
        int sent = send(client_socket, (char *)ptr, packet_size, 0);
        if (sent == SOCKET_ERROR) {
            printf("[ERROR] Erreur d'envoi au paquet %d\n", i + 1);
            break;
        }
        
        ptr += packet_size;
        remaining -= packet_size;
        printf("[SEND] Paquet %d/%d (%d octets)\n", i + 1, num_packets, sent);
    }
    
    free(file_buffer);
    printf("[INFO] Transfert termine pour %s\n", filename);
}

/**
 * Traite une requête WRITE (téléversement)
 * @param client_socket Socket du client
 * @param filename Nom du fichier
 * @param file_size Taille du fichier
 * @param num_packets Nombre de paquets attendus
 */
void handle_write(SOCKET client_socket, const char *filename, long file_size, int num_packets) {
    char response[BUFFER_SIZE];
    
    printf("[WRITE] Demande de televersement: %s (%ld octets, %d paquets)\n", 
           filename, file_size, num_packets);
    
    // Vérifie si le fichier existe déjà
    if (file_exists(filename)) {
        // Demande confirmation au client
        snprintf(response, sizeof(response), "EXISTS:File already exists, overwrite?");
        send(client_socket, response, (int)strlen(response), 0);
        printf("[INFO] Fichier existant, demande de confirmation\n");
        
        // Attend la réponse du client
        char confirm_buffer[BUFFER_SIZE];
        int recv_len = recv(client_socket, confirm_buffer, sizeof(confirm_buffer) - 1, 0);
        if (recv_len <= 0) {
            printf("[ERROR] Client deconnecte\n");
            return;
        }
        confirm_buffer[recv_len] = '\0';
        
        if (strcmp(confirm_buffer, "YES") != 0) {
            snprintf(response, sizeof(response), "ERROR:Transfer cancelled");
            send(client_socket, response, (int)strlen(response), 0);
            printf("[INFO] Transfert annule par le client\n");
            return;
        }
        printf("[INFO] Client a confirme l'ecrasement\n");
    }
    
    // Alloue la mémoire pour recevoir le fichier
    unsigned char *file_buffer = (unsigned char *)calloc(file_size, sizeof(unsigned char));
    if (file_buffer == NULL) {
        snprintf(response, sizeof(response), "ERROR:Memory allocation failed");
        send(client_socket, response, (int)strlen(response), 0);
        return;
    }
    
    // Envoie READY pour signaler qu'on est prêt à recevoir
    snprintf(response, sizeof(response), "READY");
    send(client_socket, response, (int)strlen(response), 0);
    printf("[INFO] Pret a recevoir les donnees\n");
    
    // Reçoit les paquets dans une boucle for
    unsigned char *ptr = file_buffer;
    long total_received = 0;
    
    for (int i = 0; i < num_packets; i++) {
        int expected_size = ((file_size - total_received) > PACKET_SIZE) ? 
                           PACKET_SIZE : (int)(file_size - total_received);
        
        int received = 0;
        // Boucle pour s'assurer de recevoir tout le paquet
        while (received < expected_size) {
            int r = recv(client_socket, (char *)(ptr + received), expected_size - received, 0);
            if (r <= 0) {
                printf("[ERROR] Erreur de reception au paquet %d\n", i + 1);
                free(file_buffer);
                return;
            }
            received += r;
        }
        
        ptr += received;
        total_received += received;
        printf("[RECV] Paquet %d/%d (%d octets)\n", i + 1, num_packets, received);
    }
    
    // Écrit le fichier sur le disque
    FILE *f = fopen(filename, "wb");
    if (!f) {
        free(file_buffer);
        printf("[ERROR] Impossible de creer le fichier %s\n", filename);
        return;
    }
    
    size_t written = fwrite(file_buffer, 1, file_size, f);
    fclose(f);
    free(file_buffer);
    
    if ((long)written == file_size) {
        printf("[INFO] Fichier %s ecrit avec succes (%ld octets)\n", filename, file_size);
        send(client_socket, "OK:File saved", 13, 0);
    } else {
        printf("[ERROR] Erreur d'ecriture du fichier\n");
    }
}

/**
 * Parse et traite une commande reçue
 * @param client_socket Socket du client
 * @param command Commande reçue
 */
void process_command(SOCKET client_socket, char *command) {
    char *token;
    char cmd_copy[BUFFER_SIZE];
    strncpy(cmd_copy, command, sizeof(cmd_copy) - 1);
    cmd_copy[sizeof(cmd_copy) - 1] = '\0';
    
    // Extrait la commande
    token = strtok(cmd_copy, ":");
    if (token == NULL) {
        send(client_socket, "ERROR:Invalid command", 21, 0);
        return;
    }
    
    if (strcmp(token, "GET") == 0) {
        // GET:filename
        char *filename = strtok(NULL, ":");
        if (filename == NULL) {
            send(client_socket, "ERROR:Missing filename", 22, 0);
            return;
        }
        handle_get(client_socket, filename);
    }
    else if (strcmp(token, "WRITE") == 0) {
        // WRITE:filename:size:number
        char *filename = strtok(NULL, ":");
        char *size_str = strtok(NULL, ":");
        char *num_str = strtok(NULL, ":");
        
        if (filename == NULL || size_str == NULL || num_str == NULL) {
            send(client_socket, "ERROR:Invalid WRITE format", 26, 0);
            return;
        }
        
        long file_size = atol(size_str);
        int num_packets = atoi(num_str);
        
        if (file_size <= 0 || num_packets <= 0) {
            send(client_socket, "ERROR:Invalid size or packet count", 34, 0);
            return;
        }
        
        handle_write(client_socket, filename, file_size, num_packets);
    }
    else if (strcmp(token, "LIST") == 0) {
        send_file_list(client_socket);
    }
    else {
        send(client_socket, "ERROR:Unknown command", 21, 0);
    }
}

/**
 * Fonction principale du serveur
 */
int main(int argc, char *argv[]) {
    SOCKET server_socket, client_socket;
    struct sockaddr_in server_addr, client_addr;
    socklen_t client_len = sizeof(client_addr);
    fd_set read_fds, master_fds;
    int max_fd;
    
    printf("===========================================\n");
    printf("   SERVEUR DE TRANSFERT DE FICHIERS TCP\n");
    printf("===========================================\n\n");
    
    // Initialisation Winsock (Windows uniquement)
    INIT_WINSOCK();
    
    // Initialise le tableau des clients
    init_clients();
    
    // Crée le socket serveur
    server_socket = socket(AF_INET, SOCK_STREAM, 0);
    if (server_socket == INVALID_SOCKET) {
        error_exit("Erreur creation socket");
    }
    
    // Option pour réutiliser l'adresse
    int opt = 1;
    #ifdef _WIN32
        setsockopt(server_socket, SOL_SOCKET, SO_REUSEADDR, (char *)&opt, sizeof(opt));
    #else
        setsockopt(server_socket, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    #endif
    
    // Configure l'adresse du serveur
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(SERVER_PORT);
    
    // Bind
    if (bind(server_socket, (struct sockaddr *)&server_addr, sizeof(server_addr)) == SOCKET_ERROR) {
        CLOSE_SOCKET(server_socket);
        error_exit("Erreur bind");
    }
    
    // Listen
    if (listen(server_socket, MAX_CLIENTS) == SOCKET_ERROR) {
        CLOSE_SOCKET(server_socket);
        error_exit("Erreur listen");
    }
    
    printf("[INFO] Serveur demarre sur le port %d\n", SERVER_PORT);
    printf("[INFO] En attente de connexions...\n\n");
    
    // Initialise les ensembles de descripteurs pour select()
    FD_ZERO(&master_fds);
    FD_SET(server_socket, &master_fds);
    max_fd = (int)server_socket;
    
    // Boucle principale avec select()
    while (1) {
        read_fds = master_fds;
        
        // Attend une activité sur les sockets
        if (select(max_fd + 1, &read_fds, NULL, NULL, NULL) == SOCKET_ERROR) {
            printf("[ERROR] Erreur select()\n");
            continue;
        }
        
        // Vérifie chaque socket
        for (int i = 0; i <= max_fd; i++) {
            if (FD_ISSET(i, &read_fds)) {
                if (i == server_socket) {
                    // Nouvelle connexion entrante
                    client_socket = accept(server_socket, 
                                          (struct sockaddr *)&client_addr, 
                                          &client_len);
                    
                    if (client_socket == INVALID_SOCKET) {
                        printf("[ERROR] Erreur accept()\n");
                        continue;
                    }
                    
                    // Trouve un slot libre
                    int slot = find_free_slot();
                    if (slot == -1) {
                        printf("[ERROR] Nombre maximum de clients atteint\n");
                        CLOSE_SOCKET(client_socket);
                        continue;
                    }
                    
                    // Ajoute le nouveau client
                    clients[slot].socket = client_socket;
                    clients[slot].active = 1;
                    
                    FD_SET(client_socket, &master_fds);
                    if ((int)client_socket > max_fd) {
                        max_fd = (int)client_socket;
                    }
                    
                    printf("[CONNECT] Nouveau client connecte (slot %d) depuis %s:%d\n",
                           slot, inet_ntoa(client_addr.sin_addr), 
                           ntohs(client_addr.sin_port));
                }
                else {
                    // Données d'un client existant
                    char buffer[BUFFER_SIZE];
                    int recv_len = recv(i, buffer, sizeof(buffer) - 1, 0);
                    
                    if (recv_len <= 0) {
                        // Client déconnecté
                        printf("[DISCONNECT] Client deconnecte\n");
                        FD_CLR(i, &master_fds);
                        
                        // Trouve et libère le client
                        for (int j = 0; j < MAX_CLIENTS; j++) {
                            if (clients[j].socket == i) {
                                free_client(j);
                                break;
                            }
                        }
                    }
                    else {
                        buffer[recv_len] = '\0';
                        printf("[RECV] Commande: %s\n", buffer);
                        process_command(i, buffer);
                    }
                }
            }
        }
    }
    
    // Nettoyage (jamais atteint normalement)
    CLOSE_SOCKET(server_socket);
    CLEANUP_WINSOCK();
    
    return 0;
}

