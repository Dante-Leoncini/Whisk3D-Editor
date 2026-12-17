# build_web.sh prepara las listas y opciones. Una ruta de objeto por fuente,
# incluso cuando varios directorios tienen archivos con el mismo nombre.
LUA := $(CORE)/thirdparty/lua/src
C_SRC := $(filter-out $(LUA)/lua.c $(LUA)/luac.c,$(wildcard $(LUA)/*.c)) \
         $(addprefix $(CORE)/thirdparty/quirc/,quirc.c identify.c version_db.c)
OBJ := $(addprefix $(OUT)/obj/,$(SRC:.cpp=.o) $(C_SRC:.c=.o))
OUTPUTS := $(addprefix $(OUT)/whisk3d.,html js wasm data)
.DELETE_ON_ERROR:
.PHONY: all
all: $(OUT)/linked

# Un solo enlace escribe los cuatro archivos. Si falta uno, regenerarlos juntos.
ifneq ($(words $(wildcard $(OUTPUTS))),4)
.PHONY: $(OUT)/linked
endif

$(OUT)/linked: $(OBJ) $(OUT)/link.flags $(OUT)/resources platform/web/shell.html platform/web/Makefile
	@echo "  link $(OUT)/whisk3d.html"
	@em++ -O2 $(OBJ) $(EMFLAGS) -o $(OUT)/whisk3d.html
	@touch $@

$(OUT)/obj/$(CORE)/config/w3dVersion.o: $(OUT)/version
$(OUT)/obj/%.o: %.cpp $(OUT)/compile.flags platform/web/Makefile
	@mkdir -p $(@D)
	@echo "  c++ $<"
	@em++ $(CXXFLAGS) -MMD -MP -c $< -o $@

$(OUT)/obj/%.o: %.c $(OUT)/compile.flags platform/web/Makefile
	@mkdir -p $(@D)
	@echo "  cc  $<"
	@emcc -O2 -I$(LUA) -MMD -MP -c $< -o $@

-include $(OBJ:.o=.d)
