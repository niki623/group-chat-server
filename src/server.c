#include <arpa/inet.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define PORT 8000
#define BUF_SIZE 1024
#define MAX_CLIENTS 100

int clients[100];
int client_count = 0;
pthread_mutex_t clients_mutex = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t relay_mutex =
    PTHREAD_MUTEX_INITIALIZER; // for making sure all clients receive a
                               // messages in the same order
int done_clients = 0;
int expected_clients = 0;
pthread_cond_t all_done_cond = PTHREAD_COND_INITIALIZER;
int broadcast_sent = 0;

static int recv_exact(int fd, uint8_t *buf, size_t n) {
  size_t got = 0;
  while (got < n) {
    ssize_t r = recv(fd, buf + got, n - got, 0);
    if (r <= 0)
      return -1;
    got += r;
  }
  return 0;
}

void *handle_client(void *arg) {
  int client_fd = *(int *)arg;
  free(arg);
  uint8_t buf[BUF_SIZE];

  struct sockaddr_in peer_addr;
  socklen_t addr_len = sizeof(peer_addr);
  getpeername(client_fd, (struct sockaddr *)&peer_addr, &addr_len);

  while (1) {
    uint8_t type;
    if (recv_exact(client_fd, &type, 1) < 0)
      break;
    buf[0] = type;
    if (type == 0) { // regular message
      uint8_t chat[BUF_SIZE];
      size_t pos = 0;
      while (pos < sizeof(chat)) {
        if (recv_exact(client_fd, &chat[pos], 1) < 0)
          break;
        if (chat[pos++] == '\n')
          break;
      }

      size_t relay_len = 1 + 4 + 2 + pos;
      uint8_t message[BUF_SIZE + 7];
      message[0] = 0;
      uint32_t ip = peer_addr.sin_addr.s_addr;
      uint16_t port = peer_addr.sin_port;
      memcpy(message + 1, &ip, 4);
      memcpy(message + 5, &port, 2);
      memcpy(message + 7, chat, pos);
      // send mesage to all clients, gotta lock in case threads want to
      // add/delete client
      pthread_mutex_lock(&relay_mutex);
      pthread_mutex_lock(&clients_mutex);
      for (int i = 0; i < client_count; i++) {
        send(clients[i], message, relay_len, 0);
      }
      pthread_mutex_unlock(&clients_mutex);
      pthread_mutex_unlock(&relay_mutex);
    } else if (buf[0] == 1) { // type 1 = client done
      // Remove client from list
      pthread_mutex_lock(&clients_mutex);
      done_clients++;
      int all_done = (done_clients == expected_clients);
      // check if all clients finished, exit
      if (all_done) {
        uint8_t end_msg[2] = {1, '\n'};
        for (int i = 0; i < client_count; i++) {
          send(clients[i], end_msg, 2, 0);
        }
        broadcast_sent = 1;
        pthread_cond_broadcast(&all_done_cond);
      } else {
        while (!broadcast_sent) {
          pthread_cond_wait(&all_done_cond, &clients_mutex);
        }
      }
      pthread_mutex_unlock(&clients_mutex);
      close(client_fd);
      if (all_done)
        exit(0);
      return NULL;
    }
  }
  close(client_fd);
  return NULL;
}

int main(int argc, char *argv[]) {
  if (argc != 3) {
    fprintf(stderr, "Usage: %s <port> <# of clients>\n", argv[0]);
    exit(EXIT_FAILURE);
  }
  int port = atoi(argv[1]);
  expected_clients = atoi(argv[2]);
  int server_fd = socket(AF_INET, SOCK_STREAM, 0);
  if (server_fd == -1) {
    perror("socket");
    exit(EXIT_FAILURE);
  }
  int opt = 1;
  setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

  struct sockaddr_in addr;
  memset(&addr, 0, sizeof(addr));
  addr.sin_family = AF_INET;
  addr.sin_port = htons(port);
  addr.sin_addr.s_addr = htonl(INADDR_ANY);

  if (bind(server_fd, (struct sockaddr *)&addr, sizeof(addr)) == -1) {
    perror("bind");
    exit(EXIT_FAILURE);
  }
  if (listen(server_fd, 100) == -1) {
    perror("listen");
    exit(EXIT_FAILURE);
  }

  printf("Server listening on port %d...\n", port);
  while (1) {
    int *client_fd = malloc(sizeof(int));
    *client_fd = accept(server_fd, NULL, NULL);
    if (*client_fd < 0) {
      perror("accept");
      free(client_fd);
      continue;
    }

    // Add the new client to the global list
    pthread_mutex_lock(&clients_mutex);
    if (client_count < MAX_CLIENTS) {
      clients[client_count++] = *client_fd;
    } else {
      printf("Max clients reached, rejecting connection\n");
      close(*client_fd);
      free(client_fd);
      pthread_mutex_unlock(&clients_mutex);
      continue;
    }
    pthread_mutex_unlock(&clients_mutex);
    printf("New client connected!\n");
    pthread_t tid;
    pthread_create(&tid, NULL, handle_client, client_fd);
    pthread_detach(tid);
  }

  return 0;
}
