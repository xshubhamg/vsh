#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

int main(void) {
  char buf[1024];

  printf(" ");

  if (fgets(buf, sizeof(buf), stdin) == NULL)
    return 0;

  char *args[20];
  int nargs = 0;
  char *saveptr = NULL;
  char *token = strtok_r(buf, " \t\r\n", &saveptr);

  while (token != NULL) {
    if (nargs == 19) {
      fprintf(stderr, "Too many arguments\n");
      return 1;
    }

    args[nargs++] = token;
    token = strtok_r(NULL, " \t\r\n", &saveptr);
  }

  args[nargs] = NULL;

  if (nargs == 0)
    return 0;

  pid_t pid = fork();

  if (pid == -1) {
    perror("fork");
    return 1;
  }

  if (pid > 0) {
    int status;

    if (waitpid(pid, &status, 0) == -1) {
      perror("waitpid");
      return 1;
    }

    if (WIFEXITED(status))
      return WEXITSTATUS(status);

    if (WIFSIGNALED(status))
      return 128 + WTERMSIG(status);

    return 1;
  }

  execvp(args[0], args);
  perror("execvp");
  return 127;
}
