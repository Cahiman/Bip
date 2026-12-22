# **************************************************************************** #
#  Bip's Makefile                                                              #
#    make           builds and signs Bip.app                                   #
#    make run       runs Bip in this terminal (Ctrl+C to quit)                 #
#    make test      engine tests (AddressSanitizer + UBSan) and hook tests     #
#    make preview   enlarged images of the rendering, in preview/              #
#    make login     Bip opens at every login (untick it in Bip's menu)         #
#    make hook REPO=~/path/to/repo   every commit in that repo makes Bip happy #
# **************************************************************************** #

NAME		= Bip
APP			= $(NAME).app
BIN			= $(APP)/Contents/MacOS/$(NAME)
PLIST		= $(APP)/Contents/Info.plist
# File created by codesign: marks the bundle as signed and up to date
SIGNED		= $(APP)/Contents/_CodeSignature/CodeResources

CC			= clang
CFLAGS		= -Wall -Wextra -Werror -O2 -MMD -MP
OBJCFLAGS	= $(CFLAGS) -fobjc-arc
LDFLAGS		= -framework Cocoa -framework CoreLocation -framework MapKit \
			  -framework ServiceManagement

# Pure C engine (testable on its own) + Objective-C layer
SRCS_C		= src/bip.c src/save.c src/render.c src/sky.c src/usage.c
HEADERS		= src/bip.h src/sprites.h src/usage.h
SRCS_M		= src/main.m src/monitor.m
OBJS		= $(SRCS_C:src/%.c=obj/%.o) $(SRCS_M:src/%.m=obj/%.o)
DEPS		= $(OBJS:.o=.d)

# Tests: the engine alone, with memory error and undefined behavior
# detection (the test stops at the first error)
TEST_BIN	= tests/test_bip
PREVIEW_BIN	= tests/preview
TEST_FLAGS	= -Wall -Wextra -Werror -g -Isrc \
			  -fsanitize=address,undefined -fno-sanitize-recover=all \
			  -fno-omit-frame-pointer

all: $(SIGNED)

# Re-sign whenever the binary or the Info.plist changes.
# The touch makes sure the marker is newer than the binary.
$(SIGNED): $(BIN) $(PLIST)
	codesign --force --sign - $(APP)
	@touch $@

$(BIN): $(OBJS)
	@mkdir -p $(dir $@)
	$(CC) $(OBJS) $(LDFLAGS) -o $@

$(PLIST): Info.plist
	@mkdir -p $(dir $@)
	cp Info.plist $@

obj/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

obj/%.o: src/%.m
	@mkdir -p $(dir $@)
	$(CC) $(OBJCFLAGS) -c $< -o $@

run: all
	./$(BIN)

# Adds Bip to the login items (System Settings → General → Login Items)
login: all
	./$(BIN) --open-at-login

test: $(TEST_BIN)
	./$(TEST_BIN)
	sh tests/test_hook.sh

$(TEST_BIN): tests/test_bip.c $(SRCS_C) $(HEADERS)
	$(CC) $(TEST_FLAGS) tests/test_bip.c $(SRCS_C) -o $@

# Exports PPM images, then converts them to PNG with sips (macOS)
preview: $(PREVIEW_BIN)
	@rm -rf preview
	@mkdir -p preview
	./$(PREVIEW_BIN) preview
	@for f in preview/*.ppm; do \
		sips -s format png "$$f" --out "$${f%.ppm}.png" >/dev/null && rm "$$f"; \
	done
	@echo "PNG images in preview/ (open preview to see them)"

$(PREVIEW_BIN): tests/preview.c $(SRCS_C) $(HEADERS)
	$(CC) $(TEST_FLAGS) tests/preview.c $(SRCS_C) -o $@

# Appends Bip's line to the post-commit hook of the given repo
hook:
	@if [ -z "$(REPO)" ]; then \
		echo "Usage: make hook REPO=~/path/to/repo"; exit 1; \
	fi
	@sh hook.sh "$(REPO)"

clean:
	rm -rf obj $(TEST_BIN).dSYM $(PREVIEW_BIN).dSYM tests/tmp_*

fclean: clean
	rm -rf $(APP) $(TEST_BIN) $(PREVIEW_BIN) preview

re: fclean all

-include $(DEPS)

.PHONY: all run login test preview hook clean fclean re
