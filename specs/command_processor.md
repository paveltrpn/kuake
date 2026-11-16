# Quake Command Processor Specification

## 1. Introduction
### 1.1 Synopsis
This document provides information to assist in mimicking the behavior of the Quake command processor in other programs. It presents the execution model of the Quake command processor, including buffering, parsing, and interpretation. The command processor is logically separate from the console; the latter serves merely as the presentational frontend to the former.

### 1.2 Motivation
To generalize the operations of the Quake command processor to assist in implementing a similar command processor for external projects (e.g., `snes9x`).

### 1.3 Caveat
The primary source of information is the GPL'd release of Quake 2. The sources to Quake 1 have not been used, nor those of Quake 3, though specific Quake 3 behavioral differences are noted where relevant.

---

## 2. Architecture Overview
The command processor is decomposed into two primary components:
1. **The Command Buffer**: A flat storage area for incoming text, acting as a simple cache without parsing.
2. **The Executor**: Decomposed into the **Parser** and the **Dispatcher**. It processes text and routes it to appropriate handlers. Intriguingly, the executor does not alter the command buffer, permitting text to be sent directly to the executor, bypassing the buffer entirely.

---

## 3. The Command Buffer
A flat storage area of characters that stores all text sent to the command processor. It resembles a String I/O object (file I/O interface to a string).

### 3.1 Capacity
- **Quake 2**: 8192 characters.
- **Quake 3**: 16384 characters.

### 3.2 Public Operations
- **Insert Text**: Inserts command text into the front (beginning) of the command buffer in a pre-emptive manner.
- **Append Text**: Appends command text to the back (end) of the command buffer in a first-come-first-serve (or last-come-last-serve) manner.
- **Execute Text**: Bypasses the command buffer and sends the text directly to the executor.

*Note: Components such as the game console (e.g., `/quit`) and the system-level argument handler (e.g., `quake2 +set game wf`) feed command text to the buffer via these operations.*

---

## 4. The Executor

### 4.1 Parser
The parser receives a text string and tokenizes it, populating three global (or object-member) variables that parallel the Unix notion of command-line parameters:
- `cmd_argc`: Integer counter (argument count), starting at `0` and incrementing with each parsed word.
- `cmd_argv`: Array/list of strings (argument vector) holding the parsed words.
- `cmd_args`: Flat string (argument string) containing the unparsed text starting from the second word.

The parser does not care about the meaning of any particular word; it only handles the chopping up (parsing) of text into tokens.

#### Token Types
1. **Terminator**: End-of-string condition or a newline character (`\n`). Causes the parser to terminate.
2. **Separators**: Characters that separate words (typically whitespaces: space, tab, form feed, etc.). Multiple consecutive separators are treated as a single separator. In Quake 2, any character with an ASCII code `<= 32` (except newline, which is a terminator) is treated as a separator and skipped.
3. **Comment**: C++ style comment. Two forward slashes (`//`) start a comment, continuing until a terminator. Consumes characters from the text (unlike a terminator, which stops consuming).
4. **Quoted-word**: Starts and ends with double quotes (`"`). Text within is preserved verbatim (e.g., multiple spaces remain intact). Double quotes are discarded. *Note: The parser does not support escape characters; a double quote cannot be escaped.*
5. **Word**: Starts with a character without special meaning, consists of a sequence of such non-special characters, and ends on a token with special meaning (separator, terminator, comment, or quoted-word).

### 4.2 Dispatcher
The dispatcher takes parsed arguments and treats the first word as a command. It branches to the appropriate command handler code.
- **Mechanism**: A lookup table of command names and function pointers.
- **Matching**: Loops through the lookup table, comparing command names to the first word (case-insensitive), and executes the associated function pointer on a match.
- **Parameter Access**: Command handlers access `cmd_argc`, `cmd_argv`, and `cmd_args`.

---

## 5. Built-in Commands
The Quake 2 command processor includes 4 built-in commands. All other commands are added as extensions at runtime.

1. **`exec`**: The "include" mechanism. Opens the filename specified as the first argument, reads commands from the file, and appends them to the command buffer. Limits the file size to the capacity of the command buffer.
2. **`echo`**: Echoes the command's parameter to the output (e.g., printing to the console via `Com_Printf()`).
3. **`alias`**: Creates a command alias. Binds a sequence of commands (separated by semicolons) to a command name. *(Note: Dropped in Quake 3 in favor of `vstr`)*.
4. **`wait`**: Waits one cycle before executing the next command, introducing a short delay within a chain of commands. *(Note: Expanded in Quake 3 to accept an integer parameter, e.g., `wait 3` equals `wait; wait; wait`)*.

---

## 6. The Command Cycle
The command processor requires frequent prodding to proceed with processing the command buffer (e.g., via an explicit call in a parent loop or a timer callback). The time interval between proddings should be as consistent as possible due to the semantics of the `wait` command.

### 6.1 Extraction Rules
At each prodding, the command buffer extracts one line's worth of command, consuming it, and hands it to the executor.
- Extraction terminates on an **unquoted semicolon (`;`)** or a **newline**.
- The extractor must understand quoting rules and preserve semicolons within double quotes.
- The trailing terminator (semicolon or newline) is consumed but not stored when passed to the executor.
- Double quotes in the extracted text are preserved.

### 6.2 Execution Loop
The processor continually extracts additional commands and passes them to the executor in a loop until:
1. The command buffer is emptied, OR
2. A `wait` command is encountered.
   - *Quake 2*: Stopping the loop fulfills the `wait` semantics (extraction resumes on the next prodding).
   - *Quake 3*: Requires a countdown counter for multiple wait cycles.
   
*In Quake 2, the command processor is given a timeslice by calling `Cbuf_Execute()` once per game frame.*

---

## 7. Aliasing and Variable Execution
Some cvars may contain a series of commands designed to be run at a future time.

### 7.1 `alias` (Quake 2)
- **Syntax**: `alias cmdname "content"`
- **Behavior**: Binds an alias (a sequence of commands separated by `;`) to a command name. The content is often within double quotes to preserve embedded semicolons during parsing.
- **Implementation**: Creates a new entry in the command lookup table, specially tagged to indicate an alias rather than a binding to an internal function. When executed, it appends a copy of its contents into the command buffer.

### 7.2 `vstr` (Quake 3)
- **Behavior**: A built-in command that treats its first parameter as the name of a cvar, then appends a copy of the cvar's content into the command buffer.
- **Advantage**: Eliminates the need for the `alias` command. The `set` command can be used to create alias-type commands, preventing the command lookup table from being cluttered with custom scripted commands.

---

## 8. Extension API
The command processor recognizes only a few built-in commands. Other commands (e.g., `+forward` bound to `IN_ForwardDown()`) are established at runtime by other subsystems. The processor merely provides a way to resolve the command name to a C function.

### 8.1 `AddCommand`
- **Purpose**: Adds a new entry for the command processor to recognize and binds the command name to a command handler (function pointer).
- **Implementation**: 
  - *Quake 2*: The command lookup table is dynamically reallocated with each new command.
  - *Quake 3*: The non-builtin-command lookup table resides in VM space, statically allocated from startup (name/function pointer pairs).

### 8.2 `RemoveCommand`
- **Purpose**: Removes a command entry so that the command processor no longer recognizes it.
- **Implementation**: In Quake 2, the command lookup table is dynamically reallocated with each removal.

---

## 9. References & Metadata
- **Sample Implementation (C)**: `cmdproc-20030924.c`, `cmdproc-20030924.h`
- **Sample Implementation (Python)**: `cmdproc-20040222.py` (includes documentation)
- **Created**: 2003.09.08
- **Updated**: 2004.02.22
- **Updated**: 2011.07.11 (change of e-mail contact)
- **Author**: PhaethonH (PhaethonH@gmail.com)
