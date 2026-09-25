# vsh - A minimal Unix shell in C

`vsh` is a small Unix shell written in C for learning how processes execute commands.

The current milestone reads one command, splits it into an argument vector, starts it with `fork`, and replaces the child process with `execvp`. The parent waits for the child and returns its exit status.

The next milestones are a repeated prompt, built-in commands, and shell features such as quoting, pipes, and redirections. See `LEARNING.md` for the step-by-step notes.
