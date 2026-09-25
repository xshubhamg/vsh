# vsh - A minimal Unix shell in C

`vsh` is a small Unix shell written in C for learning how processes execute commands.

The current milestone runs commands in a repeated prompt loop. Each line is split into an argument vector, started with `fork`, and replaced in the child with `execvp`. The parent waits for the child, and the loop ends at end-of-file.

The next milestones are built-in commands and shell features such as quoting, pipes, and redirections. See `LEARNING.md` for the step-by-step notes.
