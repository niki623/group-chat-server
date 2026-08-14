#include <arpa/inet.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/random.h>
#include <sys/socket.h>
#include <unistd.h>

#define BUF_SIZE 1024

int convert(uint8_t *buf, ssize_t buf_size, char *str, ssize_t str_size) {
  if (buf == NULL || str == NULL || buf_size <= 0 ||
      str_size < (buf_size * 2 + 1))
    return -1;
  for (int i = 0; i < buf_size; i++)
    sprintf(str + i * 2, "%02X", buf[i]);
  str[buf_size * 2] = '\0';
  return 0;
}

// for passing in the socket fd and where to write to
typedef struct {
  int sock;
  char *log_path;
} thread_args_t;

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

void *receive_thread(void *arg) {
  thread_args_t *args = (thread_args_t *)arg;
  int sock = args->sock;
  FILE *log_file = fopen(args->log_path, "w");
  if (log_file == NULL) {
    perror("fopen");
    exit(EXIT_FAILURE);
  }

  while (1) {
    uint8_t type;
    if (recv_exact(sock, &type, 1) < 0)
      break;
    if (type == 1) {
      uint8_t discard;
      recv_exact(sock, &discard, 1);
      break;
    }
    uint8_t header[6];
    if (recv_exact(sock, header, 6) < 0)
      break;
    // extract IP+port
    uint32_t ip;
    uint16_t port;
    memcpy(&ip, header, 4);
    memcpy(&port, header + 4, 2);

    uint8_t chat[BUF_SIZE];
    size_t pos = 0;
    while (pos < sizeof(chat)) {
      if (recv_exact(sock, &chat[pos], 1) < 0)
        goto done;
      if (chat[pos++] == '\n') {
        chat[pos - 1] = '\0';
        break;
      }
    }

    char ip_str[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &ip, ip_str, sizeof(ip_str));
    printf("%-15s%-10u%s\n", ip_str, ntohs(port), (char *)chat);
    fprintf(log_file, "%-15s%-10u%s\n", ip_str, ntohs(port), (char *)chat);
  }
done:
  fclose(log_file);
  return NULL;
}

int main(int argc, char *argv[]) {
  if (argc != 5) {
    fprintf(stderr, "Usage: %s <server IP> <port> <# messages> <log file>\n",
            argv[0]);
    exit(EXIT_FAILURE);
  }

  char *server_ip = argv[1];
  int port = atoi(argv[2]);
  int num_messages = atoi(argv[3]);
  thread_args_t args;
  args.log_path = argv[4];

  args.sock = socket(AF_INET, SOCK_STREAM, 0);
  if (args.sock < 0) {
    perror("socket");
    exit(1);
  }

  struct sockaddr_in serv_addr;
  memset(&serv_addr, 0, sizeof(serv_addr));
  serv_addr.sin_family = AF_INET;
  serv_addr.sin_port = htons(port);
  int ret = inet_pton(AF_INET, server_ip, &serv_addr.sin_addr);
  if (ret == -1) {
    perror("inet_pton");
    exit(EXIT_FAILURE);
  }
  if (connect(args.sock, (struct sockaddr *)&serv_addr,
              sizeof(struct sockaddr_in)) == -1) {
    perror("connect failed");
    exit(EXIT_FAILURE);
  }

  pthread_t tid;
  pthread_create(&tid, NULL, receive_thread, &args);

  // send random messages
  for (int i = 0; i < num_messages; i++) {
    uint8_t rand_buf[10];
    char hex_str[21];         // 10 bytes -> 20 chars + null
    getentropy(rand_buf, 10); // fills buf with 10 random bytes
    convert(rand_buf, 10, hex_str, sizeof(hex_str)); // converts binary to hex
    uint8_t message[BUF_SIZE];
    message[0] = 0;
    snprintf((char *)(message + 1), BUF_SIZE - 1, "%s\n", hex_str);
    send(args.sock, message, strlen(hex_str) + 2, 0);
  }

  // send type 1 message
  uint8_t end_msg[2] = {1, '\n'};
  send(args.sock, end_msg, 2, 0);

  // wait for receiver thread to finish
  pthread_join(tid, NULL);

  close(args.sock);
  return 0;
}
