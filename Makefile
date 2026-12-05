CC ?= gcc
PREFIX ?= /usr/local
APP_ID := io.github.mumfee.Vexi

# Auto-detect if host/sandbox has development headers for libadwaita-1
HAS_HOST_DEPS := $(shell pkg-config --exists libadwaita-1 2>/dev/null && echo 1 || echo 0)

ifeq ($(HAS_HOST_DEPS),1)
    override CFLAGS += -O2 -Wall -Wextra -Isrc -Ivendor/cjson $(shell pkg-config --cflags libadwaita-1 librsvg-2.0 cairo cairo-svg)
    LIBS := $(shell pkg-config --libs libadwaita-1 librsvg-2.0 cairo cairo-svg) -lm
    RUN = $(1)
else
    # Immutable Linux (Bluefin / Fedora Silverblue) Flatpak SDK fallback
    SDK_ID ?= org.gnome.Sdk//51
    override CFLAGS += -O2 -Wall -Wextra -Isrc -Ivendor/cjson $$(pkg-config --cflags libadwaita-1 librsvg-2.0 cairo cairo-svg)
    LIBS := $$(pkg-config --libs libadwaita-1 librsvg-2.0 cairo cairo-svg) -lm
    RUN = flatpak run --filesystem=host --command=bash $(SDK_ID) -c 'cd $(CURDIR) && $(1)'
endif

OBJ_DIR := obj
SRCS := src/main.c \
        src/color_utils.c \
        src/square_color_button.c \
        src/flag_data.c \
        src/workspace.c \
        src/svg_viewer.c \
        src/object_row.c \
        src/flag_maker_window.c \
        src/startup_window.c \
        src/flag_generator.c \
        src/path_utils.c \
        vendor/cjson/cJSON.c

OBJS := $(patsubst src/%.c,$(OBJ_DIR)/%.o,$(filter src/%,$(SRCS))) \
        $(patsubst vendor/cjson/%.c,$(OBJ_DIR)/%.o,$(filter vendor/cjson/%,$(SRCS)))

TARGET := vexi

.PHONY: all clean install test

all: $(TARGET)

$(OBJ_DIR):
	mkdir -p $(OBJ_DIR)

$(OBJ_DIR)/%.o: src/%.c | $(OBJ_DIR)
	$(call RUN,$(CC) $(CFLAGS) -c $< -o $@)

$(OBJ_DIR)/%.o: vendor/cjson/%.c | $(OBJ_DIR)
	$(call RUN,$(CC) $(CFLAGS) -c $< -o $@)

$(TARGET): $(OBJS)
	$(call RUN,$(CC) $(OBJS) $(LDFLAGS) $(LIBS) -o $@)

install: $(TARGET)
	install -Dm755 $(TARGET) $(DESTDIR)$(PREFIX)/bin/$(TARGET)
	mkdir -p $(DESTDIR)$(PREFIX)/share/vexi
	cp -rL SVGs $(DESTDIR)$(PREFIX)/share/vexi/SVGs
	cp -rL SVGs_pngs $(DESTDIR)$(PREFIX)/share/vexi/SVGs_pngs
	cp -r icons $(DESTDIR)$(PREFIX)/share/vexi/icons
	install -Dm644 logo.png $(DESTDIR)$(PREFIX)/share/vexi/logo.png
	install -Dm644 data/$(APP_ID).desktop $(DESTDIR)$(PREFIX)/share/applications/$(APP_ID).desktop
	install -Dm644 data/$(APP_ID).metainfo.xml $(DESTDIR)$(PREFIX)/share/metainfo/$(APP_ID).metainfo.xml
	install -Dm644 data/$(APP_ID).svg $(DESTDIR)$(PREFIX)/share/icons/hicolor/scalable/apps/$(APP_ID).svg
	install -Dm644 data/$(APP_ID).png $(DESTDIR)$(PREFIX)/share/icons/hicolor/512x512/apps/$(APP_ID).png
	install -Dm644 data/$(APP_ID)-256.png $(DESTDIR)$(PREFIX)/share/icons/hicolor/256x256/apps/$(APP_ID).png
	install -Dm644 data/$(APP_ID)-128.png $(DESTDIR)$(PREFIX)/share/icons/hicolor/128x128/apps/$(APP_ID).png
	install -Dm644 LICENSE $(DESTDIR)$(PREFIX)/share/licenses/$(APP_ID)/LICENSE

clean:
	rm -rf $(OBJ_DIR) $(TARGET) flagmaker test_project.flag test_project.json test_out.svg test_custom_emblem test_preview.png test_startup_preview test_preview_flag.flag test_preview_out.png test_flag_generator

test: $(TARGET)
	@echo "==> Running CLI test..."
	./$(TARGET) --help
	@echo "==> Running headless SVG export test with .flag extension..."
	@echo '{"settings":{"width_ratio":"2","height_ratio":"1","base_color":{"r":0.0,"g":0.5,"b":1.0,"a":1.0},"orientation":"horizontal"},"stripes":[{"r":1.0,"g":1.0,"b":1.0,"a":1.0},{"r":0.8,"g":0.0,"b":0.0,"a":1.0}],"objects":[{"type":"rect","width":"30","height":"30","x":"50","y":"50","rot":"45","color":{"r":1.0,"g":0.8,"b":0.0,"a":1.0}}]}' > test_project.flag
	./$(TARGET) --export test_project.flag test_out.svg
	@test -f test_out.svg && echo "Export successful! SVG generated."
	@rm -f test_project.flag test_out.svg
	@echo "==> Running custom emblem clustering and tag tests..."
	$(call RUN,$(CC) $(CFLAGS) tests/test_custom_emblem.c $(filter-out $(OBJ_DIR)/main.o,$(OBJS)) $(LIBS) -o test_custom_emblem && ./test_custom_emblem)
	@rm -f test_custom_emblem
	@echo "==> Running startup preview and flag project tests..."
	$(call RUN,$(CC) $(CFLAGS) tests/test_startup_preview.c $(filter-out $(OBJ_DIR)/main.o,$(OBJS)) $(LIBS) -o test_startup_preview && ./test_startup_preview)
	@rm -f test_startup_preview
	@echo "==> Running random flag generator tests..."
	$(call RUN,$(CC) $(CFLAGS) tests/test_flag_generator.c $(filter-out $(OBJ_DIR)/main.o,$(OBJS)) $(LIBS) -o test_flag_generator && ./test_flag_generator)
	@rm -f test_flag_generator
