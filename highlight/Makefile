CXX = g++
AR := ar
ARFLAGS := rcs

# Без этого первым target может стать служебное правило.
.DEFAULT_GOAL := all

# Удалять частично созданную цель при ошибке рецепта.
.DELETE_ON_ERROR:

# ----------------------------------------------------------------------
# Build configuration
# ----------------------------------------------------------------------

JOBS ?= 8

BEAR ?= bear
COMPILE_COMMANDS ?= compile_commands.json

# Дополнительные библиотеки грамматик для системного tree-sitter.
# Сам pkg-config tree-sitter обычно предоставляет только ядро.
TS_SYSTEM_GRAMMAR_LIBS ?=

# ----------------------------------------------------------------------
# Compiler flags
# ----------------------------------------------------------------------

CXXFLAGS = \
	-Wall \
	-Wextra \
	-Wno-unused-parameter \
	-std=c++17 \
	-O2 \
	-fdata-sections \
	-ffunction-sections \
	-fPIC \
	-flto

CPPFLAGS =

LDFLAGS = \
	-Wl,--gc-sections

LIBS = \
	-pthread

# Обязательные для проекта include-пути хранятся отдельно от CPPFLAGS.
# Это позволяет передавать CPPFLAGS через командную строку make.
PROJECT_CPPFLAGS := -Iobj

# В eval рецепт раскрывается дважды. Линкер должен получить $ORIGIN.
RPATH_FLAG := -Wl,-rpath,'$$$$ORIGIN'

# ----------------------------------------------------------------------
# tree-sitter discovery
# ----------------------------------------------------------------------

PROJECT_ROOT := $(abspath $(CURDIR)/..)
TS_ROOT := $(PROJECT_ROOT)/tree-sitter

TS_CORE_DIR  := $(TS_ROOT)/tree-sitter
TS_C_DIR     := $(TS_ROOT)/tree-sitter-c
TS_CPP_DIR   := $(TS_ROOT)/tree-sitter-cpp
TS_BASH_DIR  := $(TS_ROOT)/tree-sitter-bash
TS_CMAKE_DIR := $(TS_ROOT)/tree-sitter-cmake
TS_MAKE_DIR  := $(TS_ROOT)/tree-sitter-make
TS_CSS_DIR   := $(TS_ROOT)/tree-sitter-css
TS_GLSL_DIR  := $(TS_ROOT)/tree-sitter-glsl
TS_HTML_DIR  := $(TS_ROOT)/tree-sitter-html
TS_JS_DIR    := $(TS_ROOT)/tree-sitter-js
TS_JSON_DIR  := $(TS_ROOT)/tree-sitter-json
TS_RUST_DIR  := $(TS_ROOT)/tree-sitter-rust
TS_ZIG_DIR   := $(TS_ROOT)/tree-sitter-zig
TS_PY_DIR    := $(TS_ROOT)/tree-sitter-python

TS_XML_DIR   := $(TS_ROOT)/tree-sitter-xml/xml
TS_DTD_DIR   := $(TS_ROOT)/tree-sitter-xml/dtd
TS_XML_Q_DIR := $(TS_ROOT)/tree-sitter-xml/queries

TS_ARCHIVE_DIR ?= $(PROJECT_ROOT)

TS_ARCHIVE_ZIP := $(firstword \
	$(wildcard $(TS_ARCHIVE_DIR)/tree-sitter.zip) \
	$(wildcard $(TS_ARCHIVE_DIR)/tree-sitter*.zip))

TS_ARCHIVE_TGZ := $(firstword \
	$(wildcard $(TS_ARCHIVE_DIR)/tree-sitter*.tar.gz) \
	$(wildcard $(TS_ARCHIVE_DIR)/tree-sitter*.tgz))

# Распаковка выполняется при чтении Makefile, как и в исходном варианте.
TS_UNPACK := $(shell \
	if [ -f "$(TS_CORE_DIR)/lib/include/tree_sitter/api.h" ]; then \
		:; \
	elif [ -n "$(TS_ARCHIVE_ZIP)" ]; then \
		echo "highlight: распаковка $(TS_ARCHIVE_ZIP)" >&2; \
		if ! unzip -oq "$(TS_ARCHIVE_ZIP)" -d "$(PROJECT_ROOT)"; then \
			echo "warning: не удалось распаковать $(TS_ARCHIVE_ZIP)" >&2; \
		fi; \
	elif [ -n "$(TS_ARCHIVE_TGZ)" ]; then \
		echo "highlight: распаковка $(TS_ARCHIVE_TGZ)" >&2; \
		if ! tar -xzf "$(TS_ARCHIVE_TGZ)" -C "$(PROJECT_ROOT)"; then \
			echo "warning: не удалось распаковать $(TS_ARCHIVE_TGZ)" >&2; \
		fi; \
	else \
		echo "warning: tree-sitter не распакован: архив не найден в $(TS_ARCHIVE_DIR)" >&2; \
	fi)

# Полный список локальных библиотек, включая cmake.
# Имя библиотеки zig сохранено из исходного Makefile.
TS_LOCAL_LIBS := \
	$(TS_CORE_DIR)/libtree-sitter.a \
	$(TS_C_DIR)/libtree-sitter-c.a \
	$(TS_CPP_DIR)/libtree-sitter-cpp.a \
	$(TS_BASH_DIR)/libtree-sitter-bash.a \
	$(TS_CMAKE_DIR)/libtree-sitter-cmake.a \
	$(TS_MAKE_DIR)/libtree-sitter-make.a \
	$(TS_CSS_DIR)/libtree-sitter-css.a \
	$(TS_GLSL_DIR)/libtree-sitter-glsl.a \
	$(TS_HTML_DIR)/libtree-sitter-html.a \
	$(TS_JS_DIR)/libtree-sitter-javascript.a \
	$(TS_JSON_DIR)/libtree-sitter-json.a \
	$(TS_RUST_DIR)/libtree-sitter-rust.a \
	$(TS_ZIG_DIR)/libtree-sitter-md_view.a \
	$(TS_XML_DIR)/libtree-sitter-xml.a \
	$(TS_DTD_DIR)/libtree-sitter-dtd.a \
	$(TS_PY_DIR)/libtree-sitter-python.a

TS_C_QUERY     := $(TS_C_DIR)/queries/highlights.scm
TS_CPP_QUERY   := $(TS_CPP_DIR)/queries/highlights.scm
TS_BASH_QUERY  := $(TS_BASH_DIR)/queries/highlights.scm
TS_CMAKE_QUERY := $(TS_CMAKE_DIR)/queries/highlights.scm
TS_MAKE_QUERY  := $(TS_MAKE_DIR)/queries/highlights.scm
TS_CSS_QUERY   := $(TS_CSS_DIR)/queries/highlights.scm
TS_GLSL_QUERY  := $(TS_GLSL_DIR)/queries/highlights.scm
TS_HTML_QUERY  := $(TS_HTML_DIR)/queries/highlights.scm
TS_JS_QUERY    := $(TS_JS_DIR)/queries/highlights.scm
TS_JSON_QUERY  := $(TS_JSON_DIR)/queries/highlights.scm
TS_RUST_QUERY  := $(TS_RUST_DIR)/queries/highlights.scm
TS_ZIG_QUERY   := $(TS_ZIG_DIR)/queries/highlights.scm
TS_XML_QUERY   := $(TS_XML_Q_DIR)/xml/highlights.scm
TS_DTD_QUERY   := $(TS_XML_Q_DIR)/dtd/highlights.scm
TS_PY_QUERY    := $(TS_PY_DIR)/queries/highlights.scm

TS_QUERIES := \
	$(TS_C_QUERY) \
	$(TS_CPP_QUERY) \
	$(TS_BASH_QUERY) \
	$(TS_CMAKE_QUERY) \
	$(TS_MAKE_QUERY) \
	$(TS_CSS_QUERY) \
	$(TS_GLSL_QUERY) \
	$(TS_HTML_QUERY) \
	$(TS_JS_QUERY) \
	$(TS_JSON_QUERY) \
	$(TS_RUST_QUERY) \
	$(TS_ZIG_QUERY) \
	$(TS_XML_QUERY) \
	$(TS_DTD_QUERY) \
	$(TS_PY_QUERY)

# Проверяем наличие каждого файла, а не только непустоту списка wildcard.
TS_MISSING_LIBS := $(filter-out \
	$(wildcard $(TS_LOCAL_LIBS)),$(TS_LOCAL_LIBS))

TS_MISSING_QUERIES := $(filter-out \
	$(wildcard $(TS_QUERIES)),$(TS_QUERIES))

TS_LOCAL_CORE_OK := \
	$(wildcard $(TS_CORE_DIR)/lib/include/tree_sitter/api.h)

PKG_CONFIG ?= pkg-config

TS_PC_CFLAGS := $(shell $(PKG_CONFIG) --cflags tree-sitter 2>/dev/null)
TS_PC_LIBS   := $(shell $(PKG_CONFIG) --libs tree-sitter 2>/dev/null)
TS_PC_OK     := $(shell \
	$(PKG_CONFIG) --exists tree-sitter 2>/dev/null && echo yes)

TS_USE_LOCAL :=
TS_USE_SYSTEM :=

# Локальный backend доступен только при наличии всех его файлов.
ifneq ($(strip $(TS_LOCAL_CORE_OK)),)
ifeq ($(strip $(TS_MISSING_LIBS)),)
ifeq ($(strip $(TS_MISSING_QUERIES)),)
	TS_USE_LOCAL := yes
endif
endif
endif

ifeq ($(TS_USE_LOCAL),yes)

	TS_BACKEND := obj/TreeSitterBackend.o
	PROJECT_CPPFLAGS += -I$(TS_CORE_DIR)/lib/include

	TS_LINK := \
		-Wl,--whole-archive \
		$(TS_LOCAL_LIBS) \
		-Wl,--no-whole-archive

	# Изменение локальных библиотек должно запускать перелинковку.
	TS_LINK_DEPS := $(TS_LOCAL_LIBS)

else ifeq ($(TS_PC_OK),yes)

	# Backend также требует все файлы queries_data.h.
	ifeq ($(strip $(TS_MISSING_QUERIES)),)
		TS_USE_SYSTEM := yes
		TS_BACKEND := obj/TreeSitterBackend.o
		PROJECT_CPPFLAGS += $(TS_PC_CFLAGS)
		TS_LINK := $(TS_SYSTEM_GRAMMAR_LIBS) $(TS_PC_LIBS)
		TS_LINK_DEPS :=
	else
		TS_BACKEND := obj/NoopBackend.o
		TS_LINK :=
		TS_LINK_DEPS :=
	endif

else

	TS_BACKEND := obj/NoopBackend.o
	TS_LINK :=
	TS_LINK_DEPS :=

endif

# ----------------------------------------------------------------------
# Source files
# ----------------------------------------------------------------------

EXCLUDED_SRCS ?= navigation_invalid.cpp

SRCS := $(filter-out \
	$(EXCLUDED_SRCS) TreeSitterBackend.cpp NoopBackend.cpp, \
	$(wildcard *.cpp))

MAIN_PATTERN := ^[[:space:]]*(int|signed|auto)[[:space:]]+main[[:space:]]*\(

MAIN_SRCS := $(shell \
	for f in $(SRCS); do \
		if [ -f "$$f" ] && grep -qE '$(MAIN_PATTERN)' "$$f" 2>/dev/null; then \
			echo "$$f"; \
		fi; \
	done)

LIB_SRCS := $(filter-out $(MAIN_SRCS),$(SRCS))

LIB_OBJS  := $(patsubst %.cpp,obj/%.o,$(LIB_SRCS)) $(TS_BACKEND)
MAIN_OBJS := $(patsubst %.cpp,obj/%.o,$(MAIN_SRCS))
ALL_OBJS  := $(LIB_OBJS) $(MAIN_OBJS)

# ----------------------------------------------------------------------
# Target names
# ----------------------------------------------------------------------

PROJECT_NAME := $(notdir $(CURDIR))

STATIC_LIB := lib$(PROJECT_NAME).a
SHARED_LIB := lib$(PROJECT_NAME).so

define EXE_NAME_FOR
$(if $(filter main.cpp,$(1)),$(PROJECT_NAME),$(PROJECT_NAME)_$(basename $(1)))
endef

MAIN_EXES := $(foreach src,$(MAIN_SRCS),$(call EXE_NAME_FOR,$(src)))

# ----------------------------------------------------------------------
# Environment fingerprinting
# ----------------------------------------------------------------------

COMPILE_SIGNATURE_FILE := obj/.compile_env
LINK_SIGNATURE_FILE := obj/.link_env

CXX_PATH := $(shell command -v $(firstword $(CXX)) 2>/dev/null)
CXX_VERSION := $(shell $(CXX) --version 2>/dev/null | head -n 1)
CXX_TARGET := $(shell $(CXX) -dumpmachine 2>/dev/null)

AR_PATH := $(shell command -v $(firstword $(AR)) 2>/dev/null)
AR_VERSION := $(shell $(AR) --version 2>/dev/null | head -n 1)

# Export передаёт значения в shell через окружение, а не вставляет их
# непосредственно в текст команды. Это безопаснее для кавычек во флагах.
export BUILD_COMPILE_ENV := \
	CXX=$(CXX) | CXX_PATH=$(CXX_PATH) | CXX_VERSION=$(CXX_VERSION) | \
	CXX_TARGET=$(CXX_TARGET) | CPPFLAGS=$(CPPFLAGS) | \
	PROJECT_CPPFLAGS=$(PROJECT_CPPFLAGS) | CXXFLAGS=$(CXXFLAGS)

export BUILD_LINK_ENV := \
	CXX=$(CXX) | CXX_PATH=$(CXX_PATH) | CXX_VERSION=$(CXX_VERSION) | \
	CXX_TARGET=$(CXX_TARGET) | CXXFLAGS=$(CXXFLAGS) | \
	AR=$(AR) | AR_PATH=$(AR_PATH) | AR_VERSION=$(AR_VERSION) | \
	ARFLAGS=$(ARFLAGS) | LDFLAGS=$(LDFLAGS) | LIBS=$(LIBS) | \
	TS_LINK=$(TS_LINK) | LIB_OBJS=$(LIB_OBJS) | MAIN_EXES=$(MAIN_EXES)

.PHONY: FORCE
FORCE:

# FORCE запускает проверку при каждом вызове make.
# Время маркера меняется только при изменении его содержимого.
$(COMPILE_SIGNATURE_FILE): FORCE | obj
	@printf '%s\n' "$$BUILD_COMPILE_ENV" > $@.tmp
	@if cmp -s $@.tmp $@; then \
		rm -f $@.tmp; \
	else \
		mv -f $@.tmp $@; \
	fi

$(LINK_SIGNATURE_FILE): FORCE | obj
	@printf '%s\n' "$$BUILD_LINK_ENV" > $@.tmp
	@if cmp -s $@.tmp $@; then \
		rm -f $@.tmp; \
	else \
		mv -f $@.tmp $@; \
	fi

# ----------------------------------------------------------------------
# Main build
# ----------------------------------------------------------------------

.PHONY: all clean obj backend-info unpack-tree-sitter \
	compile-db-extras header-commands syntax-only-commands \
	bear print-vars

all: obj backend-info $(STATIC_LIB) $(SHARED_LIB) $(MAIN_EXES)

obj:
	@mkdir -p obj

backend-info:
	@if [ "$(TS_USE_LOCAL)" = "yes" ]; then \
		echo "highlight: tree-sitter (local) -> подсветка включена"; \
	elif [ "$(TS_USE_SYSTEM)" = "yes" ]; then \
		echo "highlight: tree-sitter (system) -> подсветка включена"; \
	else \
		echo "highlight: tree-sitter недоступен -> заглушка"; \
	fi

unpack-tree-sitter:
	@if [ -n "$(TS_ARCHIVE_ZIP)" ]; then \
		unzip -oq "$(TS_ARCHIVE_ZIP)" -d "$(PROJECT_ROOT)"; \
		echo "Распаковано: $(TS_ARCHIVE_ZIP)"; \
	elif [ -n "$(TS_ARCHIVE_TGZ)" ]; then \
		tar -xzf "$(TS_ARCHIVE_TGZ)" -C "$(PROJECT_ROOT)"; \
		echo "Распаковано: $(TS_ARCHIVE_TGZ)"; \
	else \
		echo "Архив tree-sitter не найден в $(TS_ARCHIVE_DIR)"; \
	fi

# ----------------------------------------------------------------------
# tree-sitter queries
# ----------------------------------------------------------------------

obj/queries_data.h: $(TS_QUERIES) | obj
	@echo "Генерация $@ из highlights.scm"
	@set -e; \
	tmp="$@.tmp"; \
	trap 'rm -f "$$tmp"' EXIT HUP INT TERM; \
	{ \
		echo "#ifndef HIGHLIGHT_QUERIES_DATA_H"; \
		echo "#define HIGHLIGHT_QUERIES_DATA_H"; \
		echo; \
		xxd -i -n highlight_c_query < "$(TS_C_QUERY)"; \
		xxd -i -n highlight_cpp_query < "$(TS_CPP_QUERY)"; \
		xxd -i -n highlight_bash_query < "$(TS_BASH_QUERY)"; \
		xxd -i -n highlight_cmake_query < "$(TS_CMAKE_QUERY)"; \
		xxd -i -n highlight_make_query < "$(TS_MAKE_QUERY)"; \
		xxd -i -n highlight_css_query < "$(TS_CSS_QUERY)"; \
		xxd -i -n highlight_glsl_query < "$(TS_GLSL_QUERY)"; \
		xxd -i -n highlight_html_query < "$(TS_HTML_QUERY)"; \
		xxd -i -n highlight_javascript_query < "$(TS_JS_QUERY)"; \
		xxd -i -n highlight_json_query < "$(TS_JSON_QUERY)"; \
		xxd -i -n highlight_rust_query < "$(TS_RUST_QUERY)"; \
		xxd -i -n highlight_zig_query < "$(TS_ZIG_QUERY)"; \
		xxd -i -n highlight_xml_query < "$(TS_XML_QUERY)"; \
		xxd -i -n highlight_dtd_query < "$(TS_DTD_QUERY)"; \
		xxd -i -n highlight_python_query < "$(TS_PY_QUERY)"; \
		echo; \
		echo "#endif"; \
	} > "$$tmp"; \
	mv -f "$$tmp" "$@"; \
	trap - EXIT HUP INT TERM

# ----------------------------------------------------------------------
# Compilation
# ----------------------------------------------------------------------

obj/TreeSitterBackend.o: TreeSitterBackend.cpp obj/queries_data.h \
		$(COMPILE_SIGNATURE_FILE) | obj
	$(CXX) $(CPPFLAGS) $(PROJECT_CPPFLAGS) $(CXXFLAGS) \
		-MMD -MP -c -o $@ $<

obj/NoopBackend.o: NoopBackend.cpp $(COMPILE_SIGNATURE_FILE) | obj
	$(CXX) $(CPPFLAGS) $(PROJECT_CPPFLAGS) $(CXXFLAGS) \
		-MMD -MP -c -o $@ $<

obj/%.o: %.cpp $(COMPILE_SIGNATURE_FILE) | obj
	$(CXX) $(CPPFLAGS) $(PROJECT_CPPFLAGS) $(CXXFLAGS) \
		-MMD -MP -c -o $@ $<

# ----------------------------------------------------------------------
# Libraries
# ----------------------------------------------------------------------

# Архив создаётся заново: ar rcs поверх старого архива не удаляет
# объектные файлы, которые исчезли из LIB_OBJS.
$(STATIC_LIB): $(LIB_OBJS) $(LINK_SIGNATURE_FILE)
	@echo "Создание статической библиотеки: $@"
	@rm -f $@.tmp
	$(AR) $(ARFLAGS) $@.tmp $(LIB_OBJS)
	@mv -f $@.tmp $@

$(SHARED_LIB): $(LIB_OBJS) $(TS_LINK_DEPS) $(LINK_SIGNATURE_FILE)
	@echo "Создание динамической библиотеки: $@"
	$(CXX) $(CXXFLAGS) -shared \
		-Wl,-soname,$@ \
		-o $@ \
		$(LIB_OBJS) \
		$(TS_LINK) \
		$(LDFLAGS) $(LIBS)

define MAKE_EXE_RULE
$(1): $(2) $(SHARED_LIB) $(LINK_SIGNATURE_FILE)
	@echo "Сборка исполняемого файла: $$@"
	$(CXX) $(CXXFLAGS) -o $$@ $(2) \
		-L. -l$(PROJECT_NAME) $(RPATH_FLAG) $(LDFLAGS) $(LIBS)
endef

$(foreach src,$(MAIN_SRCS),\
	$(eval $(call MAKE_EXE_RULE,\
		$(call EXE_NAME_FOR,$(src)),\
		obj/$(basename $(src)).o\
	))\
)

-include $(ALL_OBJS:.o=.d)

# ----------------------------------------------------------------------
# Diagnostics
# ----------------------------------------------------------------------

print-vars:
	@echo "CURDIR             = $(CURDIR)"
	@echo "CXX                = $(CXX)"
	@echo "CXX_PATH           = $(CXX_PATH)"
	@echo "CXX_VERSION        = $(CXX_VERSION)"
	@echo "CXX_TARGET         = $(CXX_TARGET)"
	@echo "TS_USE_LOCAL       = $(TS_USE_LOCAL)"
	@echo "TS_USE_SYSTEM      = $(TS_USE_SYSTEM)"
	@echo "TS_BACKEND         = $(TS_BACKEND)"
	@echo "TS_LINK            = $(TS_LINK)"
	@echo "TS_MISSING_LIBS    = $(TS_MISSING_LIBS)"
	@echo "TS_MISSING_QUERIES = $(TS_MISSING_QUERIES)"
	@echo "LIB_SRCS           = $(LIB_SRCS)"
	@echo "LIB_OBJS           = $(LIB_OBJS)"
	@echo "STATIC_LIB         = $(STATIC_LIB)"
	@echo "SHARED_LIB         = $(SHARED_LIB)"

# ----------------------------------------------------------------------
# Compilation database
# ----------------------------------------------------------------------

COMPILE_DATABASE_HEADERS := $(sort \
	$(wildcard *.h) \
	$(wildcard *.hh) \
	$(wildcard *.hpp) \
	$(wildcard *.hxx))

COMPILE_DATABASE_SYNTAX_SRCS := $(EXCLUDED_SRCS)

compile-db-extras: header-commands syntax-only-commands

header-commands:
	@for header in $(COMPILE_DATABASE_HEADERS); do \
		echo "Checking header for compilation database: $$header"; \
		$(CXX) $(CPPFLAGS) $(PROJECT_CPPFLAGS) $(CXXFLAGS) \
			-x c++ -fsyntax-only "$$header" || exit $$?; \
	done

syntax-only-commands:
	@for source in $(COMPILE_DATABASE_SYNTAX_SRCS); do \
		if [ -f "$$source" ]; then \
			echo "Checking syntax-only fixture: $$source"; \
			$(CXX) $(CPPFLAGS) $(PROJECT_CPPFLAGS) $(CXXFLAGS) \
				-fsyntax-only "$$source" || true; \
		fi; \
	done

bear:
	@command -v $(BEAR) >/dev/null 2>&1 || { \
		echo "Error: $(BEAR) not found."; \
		echo "Install Bear and repeat the command."; \
		exit 1; \
	}
	@echo "Generating $(COMPILE_COMMANDS) using $(JOBS) parallel jobs..."
	$(BEAR) --output $(COMPILE_COMMANDS) -- \
		$(MAKE) -B -j$(JOBS) all compile-db-extras
	@echo "Compilation database generated: $(COMPILE_COMMANDS)"

# ----------------------------------------------------------------------
# Cleanup
# ----------------------------------------------------------------------

clean:
	rm -rf obj $(STATIC_LIB) $(STATIC_LIB).tmp $(SHARED_LIB) $(MAIN_EXES)

