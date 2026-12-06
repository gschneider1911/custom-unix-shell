/***************************************************************************//**

  @file         main.c

  @author       Add connectors by Yanwei Wu; Fill blanks by Gabe

  @brief        Unix-style teaching shell based on Stephen Brennan's LSH.

  The shell reads, validates, tokenizes and executes commands in a loop.
  Built-ins run in the shell itself; external programs run in child processes.
  Connectors support two-command sequential execution, concurrent execution
  and communication through a pipe. This is not a full POSIX shell.

*******************************************************************************/

#include <sys/wait.h>
#include <sys/types.h>
#include <unistd.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>

int size = 64;

/*
  Function Declarations for builtin shell commands:
 */
int lsh_cd(char **args);
int lsh_help(char **args);
int lsh_exit(char **args);
int lsh_about(char **args);

/*
  Parallel arrays map command names to function pointers. Both arrays must
  use the same order so a matched name selects the correct implementation.
 */
char *builtin_str[] = {
  "cd",
  "help",
  "exit",
  "about"
};

int (*builtin_func[]) (char **) = {
  &lsh_cd,
  &lsh_help,
  &lsh_exit,
  &lsh_about
};

int lsh_num_builtins() {
  /* Divide the array size by one element to get the number of built-ins. */
  return sizeof(builtin_str) / sizeof(char *);
}

/*
  Builtin function implementations.
 */
/* Change the parent shell's working directory so future commands inherit it.
   Running chdir() in a child would leave the shell's directory unchanged. */
int lsh_cd(char **args)
{
  if (args[1] == NULL) {
    fprintf(stderr, "lsh: expected argument to \"cd\"\n");
  } else {
    if (chdir(args[1]) != 0) {
      perror("lsh");
    }
  }
  return 1;
}

int lsh_help(char **args)
{
  int i;
  printf("Stephen Brennan's LSH\n");
  printf("Type program names and arguments, and hit enter.\n");
  printf("The following are built in:\n");

  for (i = 0; i < lsh_num_builtins(); i++) {
    printf("  %s\n", builtin_str[i]);
  }

  printf("Use the man command for information on other programs.\n");
  return 1;
}

int lsh_exit(char **args)
{
  /* Zero tells lsh_loop() to stop; it is not an external program's status. */
  return 0;
}

int lsh_about(char **args)
{
  printf("CS3230 Shell Program\n");
  printf("Programmer: Gabe\n");
  printf("Built-in commands: cd, help, exit, about\n");
  printf("Features: prompt, external commands, built-in command, &, ;, |, input validation\n");
  return 1;
}

/**
  @brief Launch an external program in a child process and wait for it.
  @param args NULL-terminated argument vector; args[0] is the program name.
  @return 1 to keep the shell running, regardless of the child's exit status.

  fork() preserves the parent shell while execvp() replaces the child's
  program image. The parent collects the child's termination status.
 */
int lsh_launch(char **args)
{
  pid_t pid;
  int status;

  /* fork() returns 0 in the child, the child's PID in the parent, or -1
     if process creation fails. Both processes continue from this point. */
  pid = fork();
  if (pid == 0) {
    /* execvp() searches PATH when the name has no slash. It does not
       return on success because the child is now running another program. */
    if (execvp(args[0], args) == -1) {
      perror("lsh");
    }
    /* A failed exec must not send the child back into the shell loop. */
    exit(EXIT_FAILURE);
  } else if (pid < 0) {
    perror("lsh");
  } else {
    /* Wait for this specific child. WUNTRACED also reports stopped children;
       the loop continues until normal exit or termination by a signal. */
    do {
      waitpid(pid, &status, WUNTRACED);
    } while (!WIFEXITED(status) && !WIFSIGNALED(status));
  }

  return 1;
}

/* Task 6: | connector
   Run two external commands concurrently, connecting the first command's
   stdout to the second command's stdin through a kernel-managed pipe.
   Example: ls | wc -l */
int myPipe(char **args, int j)
{
  int fd[2];
  pid_t pid1, pid2;
  int status;

  /* Replace the connector with NULL to end the first argument vector.
     The second vector points into the same token array; no copy is needed. */
  args[j] = NULL;
  char **vector = &args[j + 1];

  if (args[0] == NULL || vector[0] == NULL) {
    fprintf(stderr, "lsh: invalid pipe command\n");
    return 1;
  }

  /* fd[0] is the read end; fd[1] is the write end. Create the pipe before
     forking so both children inherit descriptors for the same pipe. */
  if (pipe(fd) == -1) {
    perror("lsh");
    return 1;
  }

  /* First child: produce data for the pipe. */
  pid1 = fork();
  if (pid1 == 0) {
    close(fd[0]);  /* The producer does not read from the pipe. */

    /* Make stdout (descriptor 1) refer to the pipe's write end instead
       of the terminal. The executed program inherits this redirection. */
    dup2(fd[1], STDOUT_FILENO);
    close(fd[1]);  /* stdout now holds the required reference. */

    if (execvp(args[0], args) == -1) {
      perror("lsh");
    }
    exit(EXIT_FAILURE);
  } else if (pid1 < 0) {
    perror("lsh");
    close(fd[0]);
    close(fd[1]);
    return 1;
  }

  /* Second child: consume the first command's output. Start it before
     waiting for either child so a full pipe buffer can be drained. */
  pid2 = fork();
  if (pid2 == 0) {
    close(fd[1]);  /* The consumer does not write to the pipe. */

    /* Make stdin (descriptor 0) refer to the pipe's read end so the
       program receives the producer's output instead of keyboard input. */
    dup2(fd[0], STDIN_FILENO);
    close(fd[0]);

    if (execvp(vector[0], vector) == -1) {
      perror("lsh");
    }
    exit(EXIT_FAILURE);
  } else if (pid2 < 0) {
    perror("lsh");
    close(fd[0]);
    close(fd[1]);
    return 1;
  }

  /* The parent does not transfer data. Close its copies of both ends.
     Keeping a write descriptor open could prevent the reader from seeing EOF. */
  close(fd[0]);
  close(fd[1]);

  /* Both children are already running. Collect their reported statuses. */
  waitpid(pid1, &status, WUNTRACED);
  waitpid(pid2, &status, WUNTRACED);

  return 1;
}

/* Task 4: & connector
   Start two external commands without waiting between forks, then wait for
   both. Unlike Bash background execution, the shell does not immediately
   return to the prompt. The children do not communicate through a pipe. */
int myAmphersand(char **args, int j)
{
  pid_t pid1, pid2;
  int status;

  /* Replace the connector with NULL to end the first argument vector.
     The second vector points into the same token array; no copy is needed. */
  args[j] = NULL;
  char **vector = &args[j + 1];

  if (args[0] == NULL || vector[0] == NULL) {
    fprintf(stderr, "lsh: invalid & command\n");
    return 1;
  }

  /* Start the first command in its own process. */
  pid1 = fork();
  if (pid1 == 0) {
    if (execvp(args[0], args) == -1) {
      perror("lsh");
    }
    exit(EXIT_FAILURE);
  } else if (pid1 < 0) {
    perror("lsh");
    return 1;
  }

  /* Start the second command before waiting for the first to finish. */
  pid2 = fork();
  if (pid2 == 0) {
    if (execvp(vector[0], vector) == -1) {
      perror("lsh");
    }
    exit(EXIT_FAILURE);
  } else if (pid2 < 0) {
    perror("lsh");
    return 1;
  }

  waitpid(pid1, &status, WUNTRACED);
  waitpid(pid2, &status, WUNTRACED);

  return 1;
}

/* Task 5: ; connector
   Run two external commands sequentially. The second command runs after the
   first terminates, regardless of whether the first succeeded. */
int mySemicolon(char **args, int j)
{
  char **vector;

  /* End the first argument vector. lsh_launch() waits before returning. */
  args[j] = NULL;
  lsh_launch(args);

  vector = &args[j + 1];
  if (vector[0] != NULL) {
    lsh_launch(vector);
  }

  return 1;
}

/**
   @brief Dispatch a connector, built-in command or external program.
   @param args Null terminated list of arguments.
   @return 1 if the shell should continue running, 0 if it should terminate
 */
int lsh_execute(char **args)
{
  int i;

  /* Empty or rejected input produces no tokens. Keep the prompt active. */
  if (args[0] == NULL) {
    return 1;
  }

  /* Dispatch the first connector found from left to right. This simple
     parser handles one connector, not a command tree or operator precedence.
     Connector handlers launch external programs, not shell built-ins. */
  for (int j = 0; args[j] != NULL; j++)
  {
    if (strcmp(args[j], "&") == 0) {
      return myAmphersand(args, j);
    }

    if (strcmp(args[j], "|") == 0) {
      return myPipe(args, j);
    }

    if (strcmp(args[j], ";") == 0) {
      return mySemicolon(args, j);
    }
  }

  /* Match a built-in name and invoke its function in the parent shell. */
  for (i = 0; i < lsh_num_builtins(); i++) {
    if (strcmp(args[0], builtin_str[i]) == 0) {
      return (*builtin_func[i])(args);
    }
  }

  /* Anything that is not a connector or built-in is an external command. */
  return lsh_launch(args);
}

#define LSH_RL_BUFSIZE 1024

/* Read a line into dynamically allocated storage. The caller owns the
   returned buffer and must free it after command execution. */
char *lsh_read_line(void)
{
  int bufsize = LSH_RL_BUFSIZE;
  int position = 0;
  char *buffer = malloc(sizeof(char) * bufsize);
  int c;  /* getchar() returns int so EOF can be distinguished from a byte. */

  if (!buffer) {
    fprintf(stderr, "lsh: allocation error\n");
    exit(EXIT_FAILURE);
  }

  while (1) {
    c = getchar();

    if (c == EOF) {
      /* EOF ends the interactive session. Any partial input is discarded. */
      exit(EXIT_SUCCESS);
    } else if (c == '\n') {
      /* Replace the newline with a C-string terminator. */
      buffer[position] = '\0';
      return buffer;
    } else {
      buffer[position] = c;
    }
    position++;

    /* Grow the buffer before the next character or terminator is written. */
    if (position >= bufsize) {
      bufsize += LSH_RL_BUFSIZE;
      buffer = realloc(buffer, bufsize);
      if (!buffer) {
        fprintf(stderr, "lsh: allocation error\n");
        exit(EXIT_FAILURE);
      }
    }
  }
}

/* Validate input in place before tokenization. The character allowlist
   restricts supported syntax; it is not a sandbox or an authorization check.
   External programs still run with the shell's inherited permissions. */
char* process_line(char *oline)
{
  int i;
  int len = strlen(oline);

  /* (1) Enforce the assignment's 100-character limit by truncating input.
     Truncation may change the intended command; rejecting it would be safer. */
  if (len > 100) {
    fprintf(stderr, "lsh: input too long, truncating to 100 characters\n");
    oline[100] = '\0';
    len = 100;
  }

  /*
     (2) check character set
     allowed:
     - letters and digits
     - dash, dot, slash, underscore
     - spaces/tabs
     - connectors: &, ;, |
  */
  for (i = 0; i < len; i++) {
    char c = oline[i];

    if (isalnum((unsigned char)c) ||
        c == '-' || c == '.' || c == '/' || c == '_' ||
        c == ' ' || c == '\t' ||
        c == '&' || c == ';' || c == '|') {
      continue;
    } else {
      fprintf(stderr, "lsh: invalid character '%c' in input\n", c);
      oline[0] = '\0';   /* Reject the entire command as an empty string. */
      return oline;
    }
  }

  return oline;
}

#define LSH_TOK_BUFSIZE 64
#define LSH_TOK_DELIM " \t\r\n\a"

/* Split the line into a NULL-terminated array of argument pointers.
   strtok() modifies the original string and does not copy token contents.
   Only whitespace is a delimiter, so connectors need surrounding spaces.
   Quoting, escaping and shell expansions are not supported. */
char **lsh_split_line(char *line)
{
  int bufsize = LSH_TOK_BUFSIZE, position = 0;
  char **tokens = malloc(bufsize * sizeof(char*));
  char *token, **tokens_backup;

  if (!tokens) {
    fprintf(stderr, "lsh: allocation error\n");
    exit(EXIT_FAILURE);
  }

  token = strtok(line, LSH_TOK_DELIM);
  while (token != NULL) {
    tokens[position] = token;
    position++;

    /* Expand the pointer array, not the underlying command string.
       Keep the original pointer in case realloc() fails. */
    if (position >= bufsize) {
      bufsize += LSH_TOK_BUFSIZE;
      tokens_backup = tokens;
      tokens = realloc(tokens, bufsize * sizeof(char*));
      if (!tokens) {
        free(tokens_backup);
        fprintf(stderr, "lsh: allocation error\n");
        exit(EXIT_FAILURE);
      }
    }

    token = strtok(NULL, LSH_TOK_DELIM);
  }
  /* execvp() requires a NULL pointer after the final argument. */
  tokens[position] = NULL;
  return tokens;
}

/* Main read-validate-parse-execute loop. Execution returns 1 to continue
   or 0 to stop (the exit built-in). These are loop-control values. */
void lsh_loop(void)
{
  char *line, *oline;
  char **args;
  int status;

  do {
    printf("CS3230-Gabe>> ");
    fflush(stdout);  /* Display the prompt before waiting for input. */

    oline = lsh_read_line();        /* Read into a heap-allocated buffer. */
    line = process_line(oline);     /* Validate the same buffer in place. */
    args = lsh_split_line(line);    /* Build argument pointers into line. */
    status = lsh_execute(args);     /* Dispatch and run the command. */

    /* The tokens point into line, so there are only two allocations to
       release. line and oline refer to the same buffer; free it only once. */
    free(line);
    free(args);
  } while (status);
}

int main(int argc, char **argv)
{
  lsh_loop();
  return EXIT_SUCCESS;
}
