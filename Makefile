# Makefile pour l'application de transfert de fichiers TCP
# Compatible Linux/Unix

CC = gcc
CFLAGS = -Wall -Wextra -g
LDFLAGS = 

# Détection du système d'exploitation
ifeq ($(OS),Windows_NT)
    # Windows avec MinGW
    LDFLAGS += -lws2_32
    SERVER = server.exe
    CLIENT = client.exe
    RM = del /Q
else
    # Linux/Unix
    SERVER = server
    CLIENT = client
    RM = rm -f
endif

# Cibles
all: $(SERVER) $(CLIENT)

$(SERVER): server.c common.h
	$(CC) $(CFLAGS) -o $(SERVER) server.c $(LDFLAGS)

$(CLIENT): client.c common.h
	$(CC) $(CFLAGS) -o $(CLIENT) client.c $(LDFLAGS)

clean:
	$(RM) $(SERVER) $(CLIENT) *.o

# Règle pour lancer le serveur
run-server: $(SERVER)
	./$(SERVER)

# Règle pour lancer le client
run-client: $(CLIENT)
	./$(CLIENT)

.PHONY: all clean run-server run-client

