/**
 * common.h - Définitions communes pour le transfert de fichiers TCP
 * 
 * Ce fichier contient les constantes et structures partagées
 * entre le serveur et le client.
 */

#ifndef COMMON_H
#define COMMON_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
    // Windows
    #include <winsock2.h>
    #include <ws2tcpip.h>
    #pragma comment(lib, "ws2_32.lib")
    typedef int socklen_t;
    #define CLOSE_SOCKET(s) closesocket(s)
    #define INIT_WINSOCK() do { \
        WSADATA wsa; \
        if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) { \
            printf("Erreur WSAStartup: %d\n", WSAGetLastError()); \
            exit(1); \
        } \
    } while(0)
    #define CLEANUP_WINSOCK() WSACleanup()
#else
    // Linux/Unix
    #include <unistd.h>
    #include <sys/socket.h>
    #include <netinet/in.h>
    #include <arpa/inet.h>
    #include <sys/select.h>
    #define SOCKET int
    #define INVALID_SOCKET -1
    #define SOCKET_ERROR -1
    #define CLOSE_SOCKET(s) close(s)
    #define INIT_WINSOCK()
    #define CLEANUP_WINSOCK()
#endif

// Configuration réseau
#define SERVER_PORT 8888
#define SERVER_IP "127.0.0.1"

// Taille des buffers
#define PACKET_SIZE 4096        // Taille d'un paquet de données
#define BUFFER_SIZE 256         // Taille buffer pour les commandes
#define MAX_FILENAME 128        // Taille max du nom de fichier

// Commandes du protocole
#define CMD_GET "GET"
#define CMD_WRITE "WRITE"
#define CMD_LIST "LIST"
#define CMD_CONFIRM "CONFIRM"

// Réponses du protocole
#define RESP_OK "OK"
#define RESP_READY "READY"
#define RESP_ERROR "ERROR"
#define RESP_EXISTS "EXISTS"
#define RESP_YES "YES"
#define RESP_NO "NO"

// Nombre maximum de clients simultanés
#define MAX_CLIENTS 10

/**
 * Calcule le nombre de paquets nécessaires pour un fichier
 * @param file_size Taille du fichier en octets
 * @return Nombre de paquets nécessaires
 */
static inline int calculate_packets(long file_size) {
    return (int)((file_size + PACKET_SIZE - 1) / PACKET_SIZE);
}

/**
 * Affiche un message d'erreur et quitte
 * @param msg Message d'erreur
 */
static inline void error_exit(const char *msg) {
    perror(msg);
    CLEANUP_WINSOCK();
    exit(EXIT_FAILURE);
}

#endif // COMMON_H

