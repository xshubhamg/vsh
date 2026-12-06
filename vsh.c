#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#define MAX_ARGS 64

typedef enum {
  TOK_WORD,
  TOK_PIPE,
  TOK_AND,
  TOK_OR,
  TOK_SEMI,
  TOK_IN,
  TOK_OUT,
  TOK_APPEND
} token_type;

typedef struct {
  token_type type;
  char *text;
} token;

typedef struct {
  token *items;
  size_t len;
  size_t cap;
} token_list;

typedef struct {
  char *argv[MAX_ARGS + 1];
  int argc;
  char *in;
  char *out;
  int append;
} command;

typedef struct {
  command *cmds;
  size_t len;
  size_t cap;
} pipeline;

typedef struct {
  pipeline pi;
  int op; /* 0 first, TOK_SEMI, TOK_AND, TOK_OR */
} list_item;

typedef struct {
  list_item *items;
  size_t len;
  size_t cap;
  int should_exit;
  int exit_status;
} shell;

static void die(const char *what) {
  perror(what);
  exit(1);
}

static void *xrealloc(void *ptr, size_t size) {
  void *next = realloc(ptr, size);
  if (!next)
    die("realloc");
  return next;
}

static char *xstrdup(const char *s) {
  char *copy = strdup(s);
  if (!copy)
    die("strdup");
  return copy;
}

static void token_push(token_list *tokens, token_type type, char *text) {
  if (tokens->len == tokens->cap) {
    tokens->cap = tokens->cap ? tokens->cap * 2 : 16;
    tokens->items = xrealloc(tokens->items, tokens->cap * sizeof(token));
  }
  tokens->items[tokens->len++] = (token){type, text};
}

static void token_free(token_list *tokens) {
  for (size_t i = 0; i < tokens->len; i++)
    free(tokens->items[i].text);
  free(tokens->items);
  *tokens = (token_list){0};
}

static int is_operator(char c) {
  return c == '|' || c == '&' || c == ';' || c == '<' || c == '>';
}

/* Split one line into words and operators, honouring quotes and escapes. */
static int lex_line(const char *line, token_list *tokens, const char **error) {
  size_t i = 0;
  while (line[i]) {
    if (isspace((unsigned char)line[i])) {
      i++;
      continue;
    }
    if (line[i] == '#' && (i == 0 || isspace((unsigned char)line[i - 1])))
      break;

    if (is_operator(line[i])) {
      token_type type;
      if (line[i] == '|' && line[i + 1] == '|') {
        type = TOK_OR;
        i += 2;
      } else if (line[i] == '&' && line[i + 1] == '&') {
        type = TOK_AND;
        i += 2;
      } else if (line[i] == '>' && line[i + 1] == '>') {
        type = TOK_APPEND;
        i += 2;
      } else if (line[i] == '&') {
        *error = "background jobs are not supported";
        return -1;
      } else {
        switch (line[i]) {
        case '|':
          type = TOK_PIPE;
          break;
        case ';':
          type = TOK_SEMI;
          break;
        case '<':
          type = TOK_IN;
          break;
        default:
          type = TOK_OUT;
          break;
        }
        i++;
      }
      token_push(tokens, type, NULL);
      continue;
    }

    size_t cap = 32, len = 0;
    char *word = xrealloc(NULL, cap);
    int quote = 0;
    while (line[i]) {
      char c = line[i];
      if (quote == 0 && (isspace((unsigned char)c) || is_operator(c)))
        break;
      if (quote == 0 && c == '\\') {
        if (!line[i + 1]) {
          free(word);
          *error = "trailing backslash";
          return -1;
        }
        c = line[++i];
      } else if (quote == 0 && (c == '\'' || c == '"')) {
        quote = c;
        i++;
        continue;
      } else if (quote != 0 && c == quote) {
        quote = 0;
        i++;
        continue;
      } else if (quote == '"' && c == '\\' &&
                 (line[i + 1] == '"' || line[i + 1] == '\\')) {
        c = line[++i];
      }
      if (len + 2 > cap) {
        cap *= 2;
        word = xrealloc(word, cap);
      }
      word[len++] = c;
      i++;
    }
    if (quote != 0) {
      free(word);
      *error = "unterminated quote";
      return -1;
    }
    word[len] = '\0';
    token_push(tokens, TOK_WORD, word);
  }
  return 0;
}

static void command_free(command *cmd) {
  for (int i = 0; i < cmd->argc; i++)
    free(cmd->argv[i]);
  free(cmd->in);
  free(cmd->out);
  *cmd = (command){0};
}

static void pipeline_free(pipeline *p) {
  for (size_t i = 0; i < p->len; i++)
    command_free(&p->cmds[i]);
  free(p->cmds);
  *p = (pipeline){0};
}

static void shell_free(shell *sh) {
  for (size_t i = 0; i < sh->len; i++)
    pipeline_free(&sh->items[i].pi);
  free(sh->items);
  sh->items = NULL;
  sh->len = sh->cap = 0;
}

static command *pipeline_add(pipeline *p) {
  if (p->len == p->cap) {
    p->cap = p->cap ? p->cap * 2 : 4;
    p->cmds = xrealloc(p->cmds, p->cap * sizeof(command));
  }
  p->cmds[p->len] = (command){0};
  return &p->cmds[p->len++];
}

static list_item *shell_add(shell *sh, int op) {
  if (sh->len == sh->cap) {
    sh->cap = sh->cap ? sh->cap * 2 : 8;
    sh->items = xrealloc(sh->items, sh->cap * sizeof(list_item));
  }
  sh->items[sh->len] = (list_item){.op = op};
  return &sh->items[sh->len++];
}

static void command_add_arg(command *cmd, const char *word, const char **error) {
  if (cmd->argc >= MAX_ARGS) {
    *error = "too many arguments";
    return;
  }
  cmd->argv[cmd->argc++] = xstrdup(word);
  cmd->argv[cmd->argc] = NULL;
}

static int parse_tokens(const token_list *tokens, shell *sh,
                        const char **error) {
  if (tokens->len == 0)
    return 0;

  size_t i = 0;
  int op = 0;
  pipeline *cur = &shell_add(sh, op)->pi;

  while (i < tokens->len) {
    token_type type = tokens->items[i].type;
    if (type == TOK_SEMI || type == TOK_AND || type == TOK_OR) {
      if (cur->len == 0) {
        *error = "expected a command";
        return -1;
      }
      if (i + 1 == tokens->len) {
        *error = "expected a command after the operator";
        return -1;
      }
      op = type;
      cur = &shell_add(sh, op)->pi;
      i++;
      continue;
    }

    command *cmd = pipeline_add(cur);
    while (i < tokens->len) {
      token_type t = tokens->items[i].type;
      if (t == TOK_PIPE || t == TOK_SEMI || t == TOK_AND || t == TOK_OR)
        break;
      if (t == TOK_IN || t == TOK_OUT || t == TOK_APPEND) {
        if (cmd->argc == 0) {
          *error = "redirection without a command";
          return -1;
        }
        if (i + 1 >= tokens->len || tokens->items[i + 1].type != TOK_WORD) {
          *error = "redirection needs a file name";
          return -1;
        }
        char *file = xstrdup(tokens->items[i + 1].text);
        if (t == TOK_IN) {
          free(cmd->in);
          cmd->in = file;
        } else {
          free(cmd->out);
          cmd->out = file;
          cmd->append = t == TOK_APPEND;
        }
        i += 2;
        continue;
      }
      command_add_arg(cmd, tokens->items[i].text, error);
      if (*error)
        return -1;
      i++;
    }
    if (cmd->argc == 0) {
      *error = "expected a command";
      return -1;
    }
    if (i < tokens->len && tokens->items[i].type == TOK_PIPE) {
      i++;
      if (i >= tokens->len || tokens->items[i].type != TOK_WORD) {
        *error = "expected a command after |";
        return -1;
      }
      continue;
    }
    if (i < tokens->len &&
        (tokens->items[i].type == TOK_SEMI ||
         tokens->items[i].type == TOK_AND || tokens->items[i].type == TOK_OR)) {
      token_type next = tokens->items[i].type;
      op = next;
      cur = &shell_add(sh, op)->pi;
      i++;
    }
  }
  return 0;
}

static int is_builtin(const char *name) {
  static const char *names[] = {"cd",    "pwd",  "exit", "help",
                                "type",  "true", "false", "echo"};
  for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++)
    if (strcmp(name, names[i]) == 0)
      return 1;
  return 0;
}

/* A very small PATH search used by `type`; execvp does the real lookup. */
static int executable_in_path(const char *name) {
  if (strchr(name, '/'))
    return access(name, X_OK) == 0;
  const char *path = getenv("PATH");
  if (!path)
    path = "/usr/local/bin:/usr/bin:/bin";
  char *copy = xstrdup(path);
  char *save = NULL;
  int found = 0;
  for (char *dir = strtok_r(copy, ":", &save); dir;
       dir = strtok_r(NULL, ":", &save)) {
    size_t n = strlen(dir) + strlen(name) + 2;
    char *full = xrealloc(NULL, n);
    snprintf(full, n, "%s/%s", dir, name);
    if (access(full, X_OK) == 0)
      found = 1;
    free(full);
    if (found)
      break;
  }
  free(copy);
  return found;
}

static int apply_redirections(const command *cmd) {
  if (cmd->in) {
    int fd = open(cmd->in, O_RDONLY);
    if (fd < 0) {
      fprintf(stderr, "vsh: %s: %s\n", cmd->in, strerror(errno));
      return -1;
    }
    if (dup2(fd, STDIN_FILENO) < 0) {
      perror("dup2");
      close(fd);
      return -1;
    }
    close(fd);
  }
  if (cmd->out) {
    int flags = O_WRONLY | O_CREAT | (cmd->append ? O_APPEND : O_TRUNC);
    int fd = open(cmd->out, flags, 0644);
    if (fd < 0) {
      fprintf(stderr, "vsh: %s: %s\n", cmd->out, strerror(errno));
      return -1;
    }
    if (dup2(fd, STDOUT_FILENO) < 0) {
      perror("dup2");
      close(fd);
      return -1;
    }
    close(fd);
  }
  return 0;
}

static int run_builtin(shell *sh, const command *cmd) {
  if (strcmp(cmd->argv[0], "exit") == 0) {
    int status = sh->exit_status;
    if (cmd->argc > 1)
      status = atoi(cmd->argv[1]) & 0xff;
    sh->should_exit = 1;
    sh->exit_status = status;
    return status;
  }
  if (strcmp(cmd->argv[0], "cd") == 0) {
    const char *target = cmd->argc > 1 ? cmd->argv[1] : getenv("HOME");
    if (!target) {
      fprintf(stderr, "vsh: cd: HOME is not set\n");
      return 1;
    }
    char *oldpwd = getcwd(NULL, 0);
    if (chdir(target) != 0) {
      fprintf(stderr, "vsh: cd: %s: %s\n", target, strerror(errno));
      free(oldpwd);
      return 1;
    }
    char *newpwd = getcwd(NULL, 0);
    if (oldpwd) {
      setenv("OLDPWD", oldpwd, 1);
      free(oldpwd);
    }
    if (newpwd) {
      setenv("PWD", newpwd, 1);
      free(newpwd);
    }
    return 0;
  }
  if (strcmp(cmd->argv[0], "pwd") == 0) {
    char *cwd = getcwd(NULL, 0);
    if (!cwd) {
      perror("pwd");
      return 1;
    }
    printf("%s\n", cwd);
    free(cwd);
    return 0;
  }
  if (strcmp(cmd->argv[0], "type") == 0) {
    if (cmd->argc < 2) {
      fprintf(stderr, "usage: type name ...\n");
      return 1;
    }
    int status = 0;
    for (int i = 1; i < cmd->argc; i++) {
      if (is_builtin(cmd->argv[i]))
        printf("%s: builtin\n", cmd->argv[i]);
      else if (executable_in_path(cmd->argv[i]))
        printf("%s: executable\n", cmd->argv[i]);
      else {
        printf("%s: not found\n", cmd->argv[i]);
        status = 1;
      }
    }
    return status;
  }
  if (strcmp(cmd->argv[0], "true") == 0)
    return 0;
  if (strcmp(cmd->argv[0], "false") == 0)
    return 1;
  if (strcmp(cmd->argv[0], "echo") == 0) {
    for (int i = 1; i < cmd->argc; i++)
      printf("%s%s", i > 1 ? " " : "", cmd->argv[i]);
    printf("\n");
    return 0;
  }
  if (strcmp(cmd->argv[0], "help") == 0) {
    printf("vsh built-ins: cd pwd exit help type true false echo\n");
    printf("operators: | < > >> ; && ||\n");
    printf("quotes: 'literal' \"mostly literal\" and backslash escapes\n");
    return 0;
  }
  return 127;
}

static void report_status(int status) {
  if (WIFSIGNALED(status))
    fprintf(stderr, "vsh: terminated by signal %d\n", WTERMSIG(status));
}

static int wait_for(pid_t pid) {
  int status = 0;
  while (waitpid(pid, &status, 0) < 0) {
    if (errno != EINTR) {
      perror("waitpid");
      return 1;
    }
  }
  report_status(status);
  if (WIFEXITED(status))
    return WEXITSTATUS(status);
  if (WIFSIGNALED(status))
    return 128 + WTERMSIG(status);
  return 1;
}

static int run_single(shell *sh, const command *cmd) {
  if (is_builtin(cmd->argv[0])) {
    int saved_in = -1, saved_out = -1;
    if (cmd->in)
      saved_in = dup(STDIN_FILENO);
    if (cmd->out)
      saved_out = dup(STDOUT_FILENO);
    if (apply_redirections(cmd) != 0) {
      if (saved_in >= 0)
        close(saved_in);
      if (saved_out >= 0)
        close(saved_out);
      return 1;
    }
    int status = run_builtin(sh, cmd);
    fflush(stdout);
    if (saved_in >= 0) {
      dup2(saved_in, STDIN_FILENO);
      close(saved_in);
    }
    if (saved_out >= 0) {
      dup2(saved_out, STDOUT_FILENO);
      close(saved_out);
    }
    return status;
  }

  pid_t pid = fork();
  if (pid < 0) {
    perror("fork");
    return 1;
  }
  if (pid == 0) {
    signal(SIGINT, SIG_DFL);
    signal(SIGQUIT, SIG_DFL);
    if (apply_redirections(cmd) != 0)
      _exit(1);
    execvp(cmd->argv[0], cmd->argv);
    fprintf(stderr, "vsh: %s: %s\n", cmd->argv[0], strerror(errno));
    _exit(127);
  }
  return wait_for(pid);
}

static int run_pipeline(shell *sh, const pipeline *p) {
  if (p->len == 1)
    return run_single(sh, &p->cmds[0]);

  int prev_read = -1;
  pid_t *pids = xrealloc(NULL, p->len * sizeof(pid_t));
  for (size_t i = 0; i < p->len; i++) {
    int fds[2] = {-1, -1};
    if (i + 1 < p->len && pipe(fds) != 0) {
      perror("pipe");
      if (prev_read >= 0)
        close(prev_read);
      return 1;
    }
    pid_t pid = fork();
    if (pid < 0) {
      perror("fork");
      if (prev_read >= 0)
        close(prev_read);
      if (fds[0] >= 0) {
        close(fds[0]);
        close(fds[1]);
      }
      return 1;
    }
    if (pid == 0) {
      signal(SIGINT, SIG_DFL);
      signal(SIGQUIT, SIG_DFL);
      if (prev_read >= 0) {
        dup2(prev_read, STDIN_FILENO);
        close(prev_read);
      }
      if (i + 1 < p->len) {
        close(fds[0]);
        dup2(fds[1], STDOUT_FILENO);
        close(fds[1]);
      }
      if (apply_redirections(&p->cmds[i]) != 0)
        _exit(1);
      if (is_builtin(p->cmds[i].argv[0]))
        _exit(run_builtin(sh, &p->cmds[i]));
      execvp(p->cmds[i].argv[0], p->cmds[i].argv);
      fprintf(stderr, "vsh: %s: %s\n", p->cmds[i].argv[0], strerror(errno));
      _exit(127);
    }
    pids[i] = pid;
    if (prev_read >= 0)
      close(prev_read);
    prev_read = fds[0];
    if (i + 1 < p->len)
      close(fds[1]);
  }
  int status = 0;
  for (size_t i = 0; i < p->len; i++)
    status = wait_for(pids[i]);
  free(pids);
  return status;
}

static int run_line(shell *sh) {
  int status = 0;
  for (size_t i = 0; i < sh->len; i++) {
    if (i > 0) {
      int op = sh->items[i].op;
      if (op == TOK_AND && status != 0)
        continue;
      if (op == TOK_OR && status == 0)
        continue;
    }
    status = run_pipeline(sh, &sh->items[i].pi);
    sh->exit_status = status;
    if (sh->should_exit)
      break;
  }
  return status;
}

int main(void) {
  signal(SIGINT, SIG_IGN);
  signal(SIGQUIT, SIG_IGN);

  shell sh = {0};
  char *line = NULL;
  size_t line_cap = 0;

  for (;;) {
    printf("$ ");
    fflush(stdout);

    ssize_t n = getline(&line, &line_cap, stdin);
    if (n < 0)
      break;

    token_list tokens = {0};
    const char *error = NULL;
    if (lex_line(line, &tokens, &error) != 0 ||
        parse_tokens(&tokens, &sh, &error) != 0) {
      fprintf(stderr, "vsh: syntax error: %s\n", error ? error : "invalid input");
      token_free(&tokens);
      shell_free(&sh);
      continue;
    }
    token_free(&tokens);

    run_line(&sh);
    shell_free(&sh);
    if (sh.should_exit)
      break;
  }

  free(line);
  shell_free(&sh);
  return sh.exit_status;
}
