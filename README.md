# vsh - A minimal unix shell in C

This first version is kind like a joke as I m using the `system` function to run the prompt which is
under the hood calls the system's configured shell whatever it is set in my case it was `zsh` and
execute the program inside its own sub-process.
