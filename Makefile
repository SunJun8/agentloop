include $(APPDIR)/Make.defs

APP = agent

CSRCS = \
    src/agent_core.c \
    src/agent_llm.c \
    src/agent_tools.c \
    src/agent_memory.c \
    src/agent_skills.c \
    src/agent_queue.c \
    src/agent_conv.c \
    src/agent_timer.c \
    src/agent_cmd.c

VPATH = src

CFLAGS += -DAGENT_PLATFORM_LINUX=0 -DAGENT_PLATFORM_NUTTX=1
CFLAGS += -I$(APPDIR)/include/netutils

include $(APPDIR)/Application.mk
