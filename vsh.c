#include <stdio.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

int main(int argc, char *argv[]) {
  // String to hold input buffer
  char buf[1024];

  // Prompt
  printf(" ");

  // get input from the keyboard
  fgets(buf, 1024, stdin);

  // Trim newline
  char *nl = strchr(buf, '\n');
  if (nl)
    *nl = '\0';

  // Split buf into args
  char *args[20];
  int nargs = 0;
  args[nargs] = strtok(buf, " ");

  // Fork and Exec
  pid_t pid = fork();

  if (pid > 0) {
    // We are the parent
    wait(NULL);

  } else {
    // We are the child
    execlp(buf, buf, NULL);

    // Something went wrong
    fprintf(stderr, "Could not exec %s\n", buf);
  }
}
