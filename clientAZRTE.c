/**
 * client.c - Client de transfert de fichiers TCP
 * 
 * Fonctionnalités :
 * - GET:filename     : Télécharger un fichier depuis le serveur
 * - WRITE:filename   : Téléverser un fichier vers le serveur
 * - LIST             : Lister les fichiers disponibles sur le serveur
 */

#include "common.h"

// Socket global pour la connexion au serveur
SOCKET client_socket = INVALID_SOCKET;

// Prototypes des fonctions
int file_exists(const char *filename);
long get_file_size(const char *filename);

/**
 * Se connecte au serveur
 * @param ip Adresse IP du serveur
 * @param port Port du serveur
 * @return 1 si succès, 0 sinon
 */
int connect_to_server(const char *ip, int port) {
    struct sockaddr_in server_addr;
    
    // Crée le socket
    client_socket = socket(AF_INET, SOCK_STREAM, 0);
    if (client_socket == INVALID_SOCKET) {
        printf("[ERROR] Impossible de creer le socket\n");
        return 0;
    }
    
    // Configure l'adresse du serveur
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(port);
    
    #ifdef _WIN32
        server_addr.sin_addr.s_addr = inet_addr(ip);
    #else
        if (inet_pton(AF_INET, ip, &server_addr.sin_addr) <= 0) {
            printf("[ERROR] Adresse IP invalide\n");
            CLOSE_SOCKET(client_socket);
            return 0;
        }
    #endif
    
    // Connexion au serveur
    if (connect(client_socket, (struct sockaddr *)&server_addr, sizeof(server_addr)) == SOCKET_ERROR) {
        printf("[ERROR] Impossible de se connecter au serveur %s:%d\n", ip, port);
        CLOSE_SOCKET(client_socket);
        return 0;
    }
    
    printf("[INFO] Connecte au serveur %s:%d\n", ip, port);
    return 1;
}

/**
 * Télécharge un fichier depuis le serveur (GET)
 * @param filename Nom du fichier à télécharger
 */
void download_file(const char *filename) {
    char command[BUFFER_SIZE];
    char response[BUFFER_SIZE];
    
    // Envoie la commande GET
    snprintf(command, sizeof(command), "GET:%s", filename);
    if (send(client_socket, command, (int)strlen(command), 0) == SOCKET_ERROR) {
        printf("[ERROR] Erreur d'envoi de la commande\n");
        return;
    }
    
    printf("[INFO] Demande de telechargement: %s\n", filename);
    
    // Reçoit la réponse du serveur
    int recv_len = recv(client_socket, response, sizeof(response) - 1, 0);
    if (recv_len <= 0) {
        printf("[ERROR] Pas de reponse du serveur\n");
        return;
    }
    response[recv_len] = '\0';
    
    // Vérifie si erreur
    if (strncmp(response, "ERROR", 5) == 0) {
        printf("[ERROR] Serveur: %s\n", response);
        return;
    }
    
    // Parse la réponse OK:size:number
    if (strncmp(response, "OK:", 3) != 0) {
        printf("[ERROR] Reponse inattendue: %s\n", response);
        return;
    }
    
    char *size_str = response + 3;
    char *num_str = strchr(size_str, ':');
    if (num_str == NULL) {
        printf("[ERROR] Format de reponse invalide\n");
        return;
    }
    *num_str = '\0';
    num_str++;
    
    long file_size = atol(size_str);
    int num_packets = atoi(num_str);
    
    printf("[INFO] Fichier: %ld octets, %d paquets\n", file_size, num_packets);
    
    // Alloue la mémoire pour le fichier
    unsigned char *file_buffer = (unsigned char *)calloc(file_size, sizeof(unsigned char));
    if (file_buffer == NULL) {
        printf("[ERROR] Allocation memoire echouee\n");
        return;
    }
    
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
    
    // Vérifie si le fichier existe déjà localement
    if (file_exists(filename)) {
        printf("[WARN] Le fichier %s existe deja localement. Ecraser? (o/n): ", filename);
        char confirm;
        scanf(" %c", &confirm);
        if (confirm != 'o' && confirm != 'O') {
            printf("[INFO] Telechargement annule\n");
            free(file_buffer);
            return;
        }
    }
    
    // Écrit le fichier sur le disque
    FILE *f = fopen(filename, "wb");
    if (!f) {
        printf("[ERROR] Impossible de creer le fichier %s\n", filename);
        free(file_buffer);
        return;
    }
    
    size_t written = fwrite(file_buffer, 1, file_size, f);
    fclose(f);
    free(file_buffer);
    
    if ((long)written == file_size) {
        printf("[SUCCESS] Fichier %s telecharge avec succes (%ld octets)\n", filename, file_size);
    } else {
        printf("[ERROR] Erreur d'ecriture du fichier\n");
    }
}

/**
 * Vérifie si un fichier existe localement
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
 * Obtient la taille d'un fichier local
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
 * Téléverse un fichier vers le serveur (WRITE)
 * @param filename Nom du fichier à téléverser
 */
void upload_file(const char *filename) {
    char command[BUFFER_SIZE];
    char response[BUFFER_SIZE];
    
    // Vérifie si le fichier existe localement
    if (!file_exists(filename)) {
        printf("[ERROR] Fichier local non trouve: %s\n", filename);
        return;
    }
    
    // Obtient la taille du fichier
    long file_size = get_file_size(filename);
    if (file_size < 0) {
        printf("[ERROR] Impossible de lire le fichier\n");
        return;
    }
    
    int num_packets = calculate_packets(file_size);
    
    // Lit le fichier en mémoire
    unsigned char *file_buffer = (unsigned char *)calloc(file_size, sizeof(unsigned char));
    if (file_buffer == NULL) {
        printf("[ERROR] Allocation memoire echouee\n");
        return;
    }
    
    FILE *f = fopen(filename, "rb");
    if (!f) {
        printf("[ERROR] Impossible d'ouvrir le fichier\n");
        free(file_buffer);
        return;
    }
    
    size_t bytes_read = fread(file_buffer, 1, file_size, f);
    fclose(f);
    
    if ((long)bytes_read != file_size) {
        printf("[ERROR] Erreur de lecture du fichier\n");
        free(file_buffer);
        return;
    }
    
    // Envoie la commande WRITE
    snprintf(command, sizeof(command), "WRITE:%s:%ld:%d", filename, file_size, num_packets);
    if (send(client_socket, command, (int)strlen(command), 0) == SOCKET_ERROR) {
        printf("[ERROR] Erreur d'envoi de la commande\n");
        free(file_buffer);
        return;
    }
    
    printf("[INFO] Demande de televersement: %s (%ld octets, %d paquets)\n", 
           filename, file_size, num_packets);
    
    // Attend la réponse du serveur
    int recv_len = recv(client_socket, response, sizeof(response) - 1, 0);
    if (recv_len <= 0) {
        printf("[ERROR] Pas de reponse du serveur\n");
        free(file_buffer);
        return;
    }
    response[recv_len] = '\0';
    
    // Gère le cas où le fichier existe déjà sur le serveur
    if (strncmp(response, "EXISTS", 6) == 0) {
        printf("[WARN] %s\n", response + 7);
        printf("Confirmer l'ecrasement? (o/n): ");
        char confirm;
        scanf(" %c", &confirm);
        
        if (confirm == 'o' || confirm == 'O') {
            send(client_socket, "YES", 3, 0);
        } else {
            send(client_socket, "NO", 2, 0);
            printf("[INFO] Televersement annule\n");
            free(file_buffer);
            return;
        }
        
        // Attend la nouvelle réponse
        recv_len = recv(client_socket, response, sizeof(response) - 1, 0);
        if (recv_len <= 0) {
            printf("[ERROR] Pas de reponse du serveur\n");
            free(file_buffer);
            return;
        }
        response[recv_len] = '\0';
    }
    
    // Vérifie si erreur
    if (strncmp(response, "ERROR", 5) == 0) {
        printf("[ERROR] Serveur: %s\n", response);
        free(file_buffer);
        return;
    }
    
    // Vérifie si READY
    if (strncmp(response, "READY", 5) != 0) {
        printf("[ERROR] Reponse inattendue: %s\n", response);
        free(file_buffer);
        return;
    }
    
    printf("[INFO] Serveur pret, envoi des donnees...\n");
    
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
        
        // Petit délai entre les paquets pour éviter la congestion
        #ifdef _WIN32
            Sleep(10);
        #else
            usleep(10000);
        #endif
    }
    
    free(file_buffer);
    
    // Attend la confirmation finale
    recv_len = recv(client_socket, response, sizeof(response) - 1, 0);
    if (recv_len > 0) {
        response[recv_len] = '\0';
        if (strncmp(response, "OK", 2) == 0) {
            printf("[SUCCESS] Fichier televerse avec succes!\n");
        } else {
            printf("[INFO] Serveur: %s\n", response);
        }
    }
}

/**
 * Demande la liste des fichiers au serveur
 */
void list_files() {
    char response[4096];
    
    // Envoie la commande LIST
    if (send(client_socket, "LIST", 4, 0) == SOCKET_ERROR) {
        printf("[ERROR] Erreur d'envoi de la commande\n");
        return;
    }
    
    // Reçoit la réponse
    int recv_len = recv(client_socket, response, sizeof(response) - 1, 0);
    if (recv_len <= 0) {
        printf("[ERROR] Pas de reponse du serveur\n");
        return;
    }
    response[recv_len] = '\0';
    
    // Vérifie si erreur
    if (strncmp(response, "ERROR", 5) == 0) {
        printf("[ERROR] Serveur: %s\n", response);
        return;
    }
    
    // Parse et affiche la liste
    if (strncmp(response, "FILES:", 6) == 0) {
        printf("\n=== Fichiers disponibles sur le serveur ===\n");
        char *files = response + 6;
        char *token = strtok(files, ";");
        int count = 0;
        while (token != NULL) {
            if (strlen(token) > 0) {
                printf("  %d. %s\n", ++count, token);
            }
            token = strtok(NULL, ";");
        }
        if (count == 0) {
            printf("  (aucun fichier)\n");
        }
        printf("============================================\n\n");
    } else {
        printf("[INFO] Reponse: %s\n", response);
    }
}

/**
 * Affiche le menu d'aide
 */
void print_help() {
    printf("\n=== COMMANDES DISPONIBLES ===\n");
    printf("  get <filename>   - Telecharger un fichier depuis le serveur\n");
    printf("  put <filename>   - Televerser un fichier vers le serveur\n");
    printf("  list             - Lister les fichiers sur le serveur\n");
    printf("  help             - Afficher cette aide\n");
    printf("  quit             - Quitter le programme\n");
    printf("==============================\n\n");
}

/**
 * Fonction principale du client
 */
int main(int argc, char *argv[]) {
    char input[BUFFER_SIZE];
    char command[32];
    char argument[MAX_FILENAME];
    
    printf("===========================================\n");
    printf("   CLIENT DE TRANSFERT DE FICHIERS TCP\n");
    printf("===========================================\n\n");
    
    // Initialisation Winsock (Windows uniquement)
    INIT_WINSOCK();
    
    // Connexion au serveur
    if (!connect_to_server(SERVER_IP, SERVER_PORT)) {
        CLEANUP_WINSOCK();
        return 1;
    }
    
    print_help();
    
    // Boucle principale
    while (1) {
        printf("> ");
        fflush(stdout);
        
        if (fgets(input, sizeof(input), stdin) == NULL) {
            break;
        }
        
        // Enlève le retour à la ligne
        input[strcspn(input, "\n")] = '\0';
        
        // Ignore les lignes vides
        if (strlen(input) == 0) {
            continue;
        }
        
        // Parse la commande
        command[0] = '\0';
        argument[0] = '\0';
        sscanf(input, "%31s %127s", command, argument);
        
        if (strcmp(command, "get") == 0) {
            if (strlen(argument) == 0) {
                printf("[ERROR] Usage: get <filename>\n");
            } else {
                download_file(argument);
            }
        }
        else if (strcmp(command, "put") == 0) {
            if (strlen(argument) == 0) {
                printf("[ERROR] Usage: put <filename>\n");
            } else {
                upload_file(argument);
            }
        }
        else if (strcmp(command, "list") == 0) {
            list_files();
        }
        else if (strcmp(command, "help") == 0) {
            print_help();
        }
        else if (strcmp(command, "quit") == 0 || strcmp(command, "exit") == 0) {
            printf("[INFO] Deconnexion...\n");
            break;
        }
        else {
            printf("[ERROR] Commande inconnue: %s\n", command);
            printf("Tapez 'help' pour voir les commandes disponibles.\n");
        }
    }
    
    // Nettoyage
    if (client_socket != INVALID_SOCKET) {
        CLOSE_SOCKET(client_socket);
    }
    CLEANUP_WINSOCK();
    
    printf("[INFO] Programme termine.\n");
    return 0;
}

