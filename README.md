# AI Agent Framework for Embedded Systems

A lightweight AI agent framework supporting ReAct loop, tool execution,
skills system, and persistent memory. Designed for embedded MCUs (BL616/NuttX)
and Linux development/testing.

## Features

- **ReAct Loop**: Synchronous tool execution with LLM reasoning
- **Tools System**: Extensible tool registry with cJSON schema
- **Skills**: File-based markdown skills discovered at runtime
- **Memory**: Persistent SOUL.md, MEMORY.md, USER.md files
- **Timers**: Schedulable callbacks for periodic tasks
- **Dual Platform**: Linux (libcurl) and NuttX support

## Building

### Linux (CMake)

```bash
mkdir build && cd build
cmake ..
make
```

### Linux (Makefile)

```bash
make -f Makefile
```

### NuttX

Enable in menuconfig:

```
Application Configuration -> [*] AI Agent Framework
```

## Usage

### Initialize Storage

```bash
./agent --init
```

### Send Message

```bash
export ANTHROPIC_API_KEY=sk-ant-xxxxx
./agent -s "Hello, what can you do?"
```

### Check Status

```bash
./agent --status
```

## Directory Structure

```
/data/.agent/
├── SOUL.md      # Agent personality
├── MEMORY.md    # Persistent memories
├── USER.md      # User preferences
└── skills/      # Skill definitions
    ├── skill-creator.md
    └── ...
```

## Skills

Skills are markdown files in the skills/ directory. Format:

```markdown
# skill-name

Brief description.

## When to use
Conditions for LLM to decide if this skill applies.

## Instructions
Detailed instructions for LLM to follow.
```

## License

MIT
