/* client_main.c - mini-redis-cli (Module VI): sends the commands you type
   (or pipe in) to the server and prints the replies */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include "config.h"
#include "protocol.h"

/* Sends one command line and prints the reply line. Returns 0 if ok. */
static int send_command(int sock, const char *line)
{
    char reply[REPLY_SIZE];

    if (send_line(sock, line) < 0 || read_line(sock, reply, sizeof(reply)) < 0) {
        printf("lost connection to the server\n");
        return -1;
    }
    printf("%s\n", reply);
    return 0;
}

int main(void)
{
    struct sockaddr_in address;
    char line[LINE_SIZE];
    int sock = socket(AF_INET, SOCK_STREAM, 0);

    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = inet_addr("127.0.0.1");
    address.sin_port = htons(PORT);
    if (sock < 0 || connect(sock, (struct sockaddr *)&address, sizeof(address)) < 0) {
        perror("connect() failed (is the server running?)");
        return 1;
    }

    printf("Connected to Mini-Redis on port %d. Commands: SET GET DEL INCR TTL KEYS SAVE QUIT SHUTDOWN\n", PORT);
    while (1) {
        printf("mini-redis> ");
        fflush(stdout);
        if (fgets(line, sizeof(line), stdin) == NULL) {
            break;                                  /* Ctrl+D */
        }
        line[strcspn(line, "\n")] = '\0';           /* remove the '\n' from fgets */
        if (line[0] == '\0') {
            continue;
        }
        if (send_command(sock, line) != 0) {
            break;
        }
        if (strcmp(line, "QUIT") == 0 || strcmp(line, "SHUTDOWN") == 0 ||
            strcmp(line, "quit") == 0 || strcmp(line, "shutdown") == 0) {
            break;
        }
    }
    close(sock);
    return 0;
}
