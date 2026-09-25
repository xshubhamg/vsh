#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

int main(void) {
  char buf[1024];

  for (;;) {
    printf(" ");
    fflush(stdout);

    if (fgets(buf, sizeof(buf), stdin) == NULL)
      return 0;

    if (strchr(buf, '\n') == NULL) {
      int c;

      fprintf(stderr, "Input line too long\n");
      while ((c = getchar()) != '\n' && c != EOF)
        ;
      continue;
    }

    char *args[20];
    int nargs = 0;
    char *saveptr = NULL;
    char *token = strtok_r(buf, " \t\r\n", &saveptr);

    while (token != NULL) {
      if (nargs == 19) {
        fprintf(stderr, "Too many arguments\n");
        break;
      }

      args[nargs++] = token;
      token = strtok_r(NULL, " \t\r\n", &saveptr);
    }

    if (nargs == 19 && token != NULL) {
      while ((token = strtok_r(NULL, " \t\r\n", &saveptr)) != NULL)
        ;
      continue;
    }

    args[nargs] = NULL;

    if (nargs == 0)
      continue;

    pid_t pid = fork();

    if (pid == -1) {
      perror("fork");
      continue;
    }

    if (pid > 0) {
      if (waitpid(pid, NULL, 0) == -1)
        perror("waitpid");
      continue;
    }

    execvp(args[0], args);
    perror("execvp");
    return 127;
  }
}
