# Custom Unix Shell

A lightweight Unix-style command-line shell written in C for an operating systems course (CS3230). Built on the LSH teaching shell, this project explores process creation, command execution, interprocess communication (IPC), file descriptors, and input handling using POSIX interfaces.

## Features

- Interactive command prompt
- External program execution using `fork()`, `execvp()`, and `waitpid()`
- Built-in commands: `cd`, `help`, `about`, and `exit`
- Two-command pipelines using `pipe()` and `dup2()`
- Sequential command execution with `;`
- Concurrent process execution with `&`
- Character allowlist and input length checking
- Dynamic memory allocation and whitespace-based command parsing

## Build and Run

Requires GCC (or another compatible C compiler) and a POSIX environment such as Linux, macOS, or Windows Subsystem for Linux (WSL).

```bash
gcc -Wall -Wextra main.c -o shell
./shell
```

## Usage

Enter commands at the `CS3230-Gabe>>` prompt.

| Command | Behavior |
| --- | --- |
| `ls -la` | Executes an external program with arguments. |
| `cd /tmp` | Changes the shell's working directory. |
| `ls ; pwd` | Runs two external commands sequentially. |
| `sleep 2 & sleep 3` | Runs two external commands concurrently, then waits for both. |
| `ls \| wc -l` | Sends the first command's standard output to the second command's standard input. |
| `help` | Lists built-in commands. |
| `about` | Displays project information. |
| `exit` | Terminates the shell. |

Connectors must be separated from commands by whitespace.

## How It Works

The shell follows a read–validate–parse–execute loop:

```text
User input
    |
    v
lsh_read_line()   Read input into a dynamically allocated buffer
    |
    v
process_line()    Validate characters and input length
    |
    v
lsh_split_line()  Tokenize input into an argument vector
    |
    v
lsh_execute()     Dispatch a connector, built-in, or external command
    |
    v
Free memory and return to the prompt
```

### Process Management

External commands run in child processes created with `fork()`. Each child calls `execvp()` to replace its process image with the requested program. The parent shell uses `waitpid()` to wait for its children and collect their status.

Built-in commands execute directly in the parent shell. This allows commands such as `cd` to change the shell's own working directory.

### Interprocess Communication

For a command such as `ls | wc -l`, the shell creates a pipe and forks two child processes. The first child's standard output is redirected to the pipe's write end, and the second child's standard input is redirected to the read end using `dup2()`.

```text
ls (child 1) ----> kernel pipe ----> wc -l (child 2)
   stdout          write/read            stdin
```

Unused file descriptors are closed in each process so the receiving program can detect end-of-file once all writers have closed their endpoints.

## Core Functions

| Function | Responsibility |
| --- | --- |
| `lsh_loop()` | Manages the interactive shell lifecycle. |
| `lsh_read_line()` | Reads input and grows the buffer as needed. |
| `process_line()` | Checks input length and permitted characters. |
| `lsh_split_line()` | Produces a NULL-terminated argument vector. |
| `lsh_execute()` | Dispatches commands and connectors. |
| `lsh_launch()` | Creates a child process and executes an external command. |
| `myPipe()` | Connects two external commands through a pipe. |
| `myAmphersand()` | Runs two external commands concurrently. |
| `mySemicolon()` | Runs two external commands sequentially. |

## Known Limitations

This is an educational shell, not a full POSIX-compatible shell or a replacement for Bash.

- Supports one connector between two external commands; no multi-stage pipelines or operator precedence.
- Built-in commands are not supported within connector expressions.
- The `&` connector waits for both commands rather than providing traditional background execution or job control.
- Quoted arguments, escaping, wildcard expansion, environment-variable expansion, and file redirection are not implemented.
- Input exceeding 100 characters is truncated rather than rejected.
- Error handling for malformed commands and failed system calls could be improved.
- Input validation restricts accepted syntax but does not sandbox programs or restrict their operating-system privileges.

## Future Improvements

- Develop a parser that supports multiple connectors and quoted arguments.
- Implement background execution, signal handling, and job control.
- Strengthen system-call error handling and child-process cleanup.
- Reject oversized input instead of truncating it.
- Add automated tests for parsing, execution, and edge cases.

## Acknowledgments

- Stephen Brennan — original LSH teaching shell.
- Yanwei Wu — course-provided connector framework, as credited in `main.c`.
- Gabe Schneider — completed the CS3230 shell implementation using the provided code and assignment framework.
