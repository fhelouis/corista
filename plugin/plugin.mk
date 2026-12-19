# FCP CORISTA - plugin AU e VST3 (incluso dal Makefile principale), dal Makefile di FCP PRECISION
#   make plugins          build/plugins/FCP CORISTA.component e FCP CORISTA.vst3
#   make install-plugins  copia in ~/Library/Audio/Plug-Ins (Components e VST3)
#   make plugin-test      prove del nucleo e dell'AU dal bundle (+ validatore VST3 se c'e')

VST3SDK   := ../PRECISION/third_party/vst3sdk
PLUG_OUT  := $(BUILD)/plugins
PLUG_OBJ  := $(BUILD)/obj
AU_BUNDLE := $(PLUG_OUT)/FCP CORISTA.component
VST_BUNDLE:= $(PLUG_OUT)/FCP CORISTA.vst3
PLUG_CXX  := $(CXX) $(ARCHS) $(MINOS) -O3 -std=c++17 -fvisibility=hidden -Iengine/include
PLUG_FW   := -framework AudioToolbox -framework AudioUnit -framework CoreAudio -framework CoreFoundation -framework Cocoa -framework WebKit
UI_FILES  := ui/index.html ui/style.css ui/guide.js ui/app.js ui/about.js ui/editor.js ui/mock.js ui/symbol.svg
CORE_SRC  := plugin/core/CoristaCore.cpp plugin/core/Account.cpp plugin/core/ProjectDir.cpp
CORE_HDR  := plugin/core/CoristaCore.h plugin/core/Account.h plugin/core/ProjectDir.h plugin/ui/WebEditor.h $(ENGINE_HDR)

SDK_SRC := \
  $(VST3SDK)/base/source/baseiids.cpp $(VST3SDK)/base/source/fbuffer.cpp $(VST3SDK)/base/source/fdebug.cpp \
  $(VST3SDK)/base/source/fobject.cpp $(VST3SDK)/base/source/fstreamer.cpp $(VST3SDK)/base/source/fstring.cpp \
  $(VST3SDK)/base/source/timer.cpp $(VST3SDK)/base/source/updatehandler.cpp $(VST3SDK)/base/thread/source/flock.cpp \
  $(VST3SDK)/pluginterfaces/base/conststringtable.cpp $(VST3SDK)/pluginterfaces/base/coreiids.cpp \
  $(VST3SDK)/pluginterfaces/base/funknown.cpp $(VST3SDK)/pluginterfaces/base/ustring.cpp \
  $(VST3SDK)/public.sdk/source/common/commoniids.cpp $(VST3SDK)/public.sdk/source/common/pluginview.cpp \
  $(VST3SDK)/public.sdk/source/common/commonstringconvert.cpp \
  $(VST3SDK)/public.sdk/source/main/pluginfactory.cpp $(VST3SDK)/public.sdk/source/main/macmain.cpp \
  $(VST3SDK)/public.sdk/source/main/moduleinit.cpp \
  $(VST3SDK)/public.sdk/source/vst/vstsinglecomponenteffect.cpp $(VST3SDK)/public.sdk/source/vst/vstcomponentbase.cpp \
  $(VST3SDK)/public.sdk/source/vst/vstbus.cpp $(VST3SDK)/public.sdk/source/vst/vstparameters.cpp \
  $(VST3SDK)/public.sdk/source/vst/vstinitiids.cpp $(VST3SDK)/public.sdk/source/vst/utility/stringconvert.cpp \
  $(VST3SDK)/pluginterfaces/base/funknownimpl.cpp
SDK_SRC   := $(wildcard $(SDK_SRC))
SDK_FLAGS := -I$(VST3SDK) -DRELEASE=1 -Wno-everything
SDK_OBJ   := $(patsubst $(VST3SDK)/%.cpp,$(PLUG_OBJ)/vst3sdk/%.o,$(SDK_SRC))
ENGINE_OBJ:= $(patsubst engine/src/%.cpp,$(PLUG_OBJ)/engine/%.o,$(ENGINE_SRC))

.PHONY: plugins au vst3 install-plugins plugin-test

plugins: au vst3
au: $(PLUG_OUT)/au.stamp
vst3: $(PLUG_OUT)/vst3.stamp

$(PLUG_OBJ)/vst3sdk/%.o: $(VST3SDK)/%.cpp
	@mkdir -p "$(dir $@)"
	$(PLUG_CXX) $(SDK_FLAGS) -c "$<" -o "$@"
$(PLUG_OBJ)/engine/%.o: engine/src/%.cpp $(ENGINE_HDR)
	@mkdir -p "$(dir $@)"
	$(PLUG_CXX) -Wall -Wextra -c "$<" -o "$@"
$(PLUG_OBJ)/core.o: plugin/core/CoristaCore.cpp $(CORE_HDR)
	@mkdir -p "$(dir $@)"
	$(PLUG_CXX) -Wall -Wextra -c plugin/core/CoristaCore.cpp -o "$@"
$(PLUG_OBJ)/account.o: plugin/core/Account.cpp plugin/core/Account.h $(ENGINE_HDR)
	@mkdir -p "$(dir $@)"
	$(PLUG_CXX) -Wall -Wextra -c plugin/core/Account.cpp -o "$@"
$(PLUG_OBJ)/account-net.o: plugin/core/AccountNet.mm plugin/core/Account.h
	@mkdir -p "$(dir $@)"
	$(PLUG_CXX) -fobjc-arc -Wall -c plugin/core/AccountNet.mm -o "$@"
$(PLUG_OBJ)/project.o: plugin/core/ProjectDir.cpp plugin/core/ProjectDir.h $(ENGINE_HDR)
	@mkdir -p "$(dir $@)"
	$(PLUG_CXX) -Wall -Wextra -c plugin/core/ProjectDir.cpp -o "$@"
$(PLUG_OBJ)/project-mac.o: plugin/core/ProjectDirMac.mm plugin/core/ProjectDir.h
	@mkdir -p "$(dir $@)"
	$(PLUG_CXX) -fobjc-arc -Wall -c plugin/core/ProjectDirMac.mm -o "$@"
CORE_OBJ := $(PLUG_OBJ)/core.o $(PLUG_OBJ)/account.o $(PLUG_OBJ)/account-net.o $(PLUG_OBJ)/project.o $(PLUG_OBJ)/project-mac.o
$(PLUG_OBJ)/au/CoristaAU.o: plugin/au/CoristaAU.cpp plugin/au/CoristaAU.h $(CORE_HDR)
	@mkdir -p "$(dir $@)"
	$(PLUG_CXX) -Wall -Wextra -Wno-unused-parameter -c "$<" -o "$@"
$(PLUG_OBJ)/au/CoristaAUView.o: plugin/au/CoristaAUView.mm plugin/au/CoristaAU.h $(CORE_HDR)
	@mkdir -p "$(dir $@)"
	$(PLUG_CXX) -fobjc-arc -Wall -c "$<" -o "$@"
$(PLUG_OBJ)/ui-au.o: plugin/ui/WebEditor.mm $(CORE_HDR)
	@mkdir -p "$(dir $@)"
	$(PLUG_CXX) -fobjc-arc -Wall -DCORISTA_UI_SUFFIX=_AU -c "$<" -o "$@"
$(PLUG_OBJ)/ui-vst3.o: plugin/ui/WebEditor.mm $(CORE_HDR)
	@mkdir -p "$(dir $@)"
	$(PLUG_CXX) -fobjc-arc -Wall -DCORISTA_UI_SUFFIX=_VST3 -c "$<" -o "$@"
$(PLUG_OBJ)/vst3/CoristaVST3.o: plugin/vst3/CoristaVST3.cpp $(CORE_HDR)
	@mkdir -p "$(dir $@)"
	$(PLUG_CXX) $(SDK_FLAGS) -c "$<" -o "$@"

define plug_resources
	@mkdir -p "$(1)/Contents/Resources/ui"
	cp $(UI_FILES) "$(1)/Contents/Resources/ui/"
	cp LICENSE.txt "$(1)/Contents/Resources/LICENSE.txt"
endef

# Logic tiene in memoria il nome dell'AU finche' l'intero "version" di AudioComponents non cambia (12/12/2026): la build si
# ferma se quell'intero (maggiore*65536 + minore*256 + correzione), gli Info.plist o il VST3 non seguono la versione del plugin
.PHONY: au-version
au-version:
	@v=$$(sed -n 's/.*kCoristaVersion = "\([0-9.]*\)".*/\1/p' plugin/core/CoristaCore.h | head -1); \
	want=$$(echo "$$v" | awk -F. 'NF==3 {print $$1*65536 + $$2*256 + $$3}'); P=/usr/libexec/PlistBuddy; err=0; \
	[ -n "$$want" ] || { echo "ERRORE: versione non trovata in plugin/core/CoristaCore.h"; exit 1; }; \
	dice() { [ "$$2" = "$$3" ] || { echo "ERRORE: $$1 e' $$2, deve essere $$3 (versione $$v)"; err=1; }; }; \
	for f in plugin/au/Info.plist plugin/vst3/Info.plist; do for k in CFBundleShortVersionString CFBundleVersion; do \
	  dice "$$f $$k" "$$($$P -c "Print $$k" $$f)" "$$v"; done; done; \
	dice "plugin/au/Info.plist AudioComponents version" "$$($$P -c 'Print AudioComponents:0:version' plugin/au/Info.plist)" "$$want"; \
	grep "kVstVersionString" plugin/vst3/CoristaVST3.cpp | grep -q "\"$$v\", kVstVersionString" || { echo "ERRORE: plugin/vst3/CoristaVST3.cpp non dichiara la versione $$v"; err=1; }; \
	exit $$err

AU_OBJ := $(PLUG_OBJ)/au/CoristaAU.o $(PLUG_OBJ)/au/CoristaAUView.o $(PLUG_OBJ)/ui-au.o $(CORE_OBJ) $(ENGINE_OBJ)
$(PLUG_OUT)/au.stamp: $(AU_OBJ) plugin/au/Info.plist plugin/au/exports.txt $(UI_FILES) | au-version
	@mkdir -p "$(AU_BUNDLE)/Contents/MacOS"
	cp plugin/au/Info.plist "$(AU_BUNDLE)/Contents/Info.plist"
	printf 'BNDL????' > "$(AU_BUNDLE)/Contents/PkgInfo"
	$(call plug_resources,$(AU_BUNDLE))
	$(PLUG_CXX) -bundle -o "$(AU_BUNDLE)/Contents/MacOS/FCP CORISTA" $(AU_OBJ) $(PLUG_FW) -exported_symbols_list plugin/au/exports.txt
	codesign --force --sign - "$(AU_BUNDLE)"
	touch $@

VST_OBJ := $(PLUG_OBJ)/vst3/CoristaVST3.o $(PLUG_OBJ)/ui-vst3.o $(CORE_OBJ) $(ENGINE_OBJ) $(SDK_OBJ)
$(PLUG_OUT)/vst3.stamp: $(VST_OBJ) plugin/vst3/Info.plist $(UI_FILES)
	@mkdir -p "$(VST_BUNDLE)/Contents/MacOS"
	cp plugin/vst3/Info.plist "$(VST_BUNDLE)/Contents/Info.plist"
	printf 'BNDL????' > "$(VST_BUNDLE)/Contents/PkgInfo"
	$(call plug_resources,$(VST_BUNDLE))
	cp $(VST3SDK)/LICENSE.txt "$(VST_BUNDLE)/Contents/Resources/LICENSE-VST3SDK.txt"
	$(PLUG_CXX) -bundle -o "$(VST_BUNDLE)/Contents/MacOS/FCP CORISTA" $(VST_OBJ) $(PLUG_FW) -exported_symbols_list $(VST3SDK)/public.sdk/source/main/macexport.exp
	codesign --force --sign - "$(VST_BUNDLE)"
	touch $@

install-plugins: plugins
	mkdir -p "$(HOME)/Library/Audio/Plug-Ins/Components" "$(HOME)/Library/Audio/Plug-Ins/VST3"
	rm -rf "$(HOME)/Library/Audio/Plug-Ins/Components/FCP CORISTA.component" "$(HOME)/Library/Audio/Plug-Ins/VST3/FCP CORISTA.vst3"
	cp -R "$(AU_BUNDLE)" "$(HOME)/Library/Audio/Plug-Ins/Components/"
	cp -R "$(VST_BUNDLE)" "$(HOME)/Library/Audio/Plug-Ins/VST3/"
	killall -9 AudioComponentRegistrar 2>/dev/null || true
	@echo "Installati. Prova AU: auval -v aufx Cori Fcpl"

$(BUILD)/plugin_test: tests/plugin_test.cpp $(CORE_SRC) $(CORE_HDR) $(ENGINE_SRC) plugin/core/AccountNet.mm plugin/core/ProjectDirMac.mm | $(BUILD)
	$(CXX) $(CXXFLAGS) -Itests -fobjc-arc -o $@ tests/plugin_test.cpp $(CORE_SRC) plugin/core/AccountNet.mm plugin/core/ProjectDirMac.mm $(ENGINE_SRC) -framework Foundation -framework AppKit
plugin-test: $(BUILD)/plugin_test
	./$(BUILD)/plugin_test
# cartella del progetto: regole delle DAW, riprese e MIDI nel progetto, progetto mandato a un altro computer
$(BUILD)/project_test: tests/project_test.cpp $(CORE_SRC) $(CORE_HDR) $(ENGINE_SRC) plugin/core/AccountNet.mm plugin/core/ProjectDirMac.mm | $(BUILD)
	$(CXX) $(CXXFLAGS) -Itests -fobjc-arc -o $@ tests/project_test.cpp $(CORE_SRC) plugin/core/AccountNet.mm plugin/core/ProjectDirMac.mm $(ENGINE_SRC) -framework Foundation -framework AppKit
.PHONY: project-test
project-test: $(BUILD)/project_test
	./$(BUILD)/project_test

# l'AU compilato, caricato come fa una DAW
$(BUILD)/au_host: tests/daw/au_host.cpp $(ENGINE_SRC) $(ENGINE_HDR) | $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ tests/daw/au_host.cpp $(ENGINE_SRC) -framework AudioToolbox -framework AudioUnit -framework CoreFoundation
.PHONY: au-test
au-test: au $(BUILD)/au_host
	FCP_CORISTA_ARM=1 ./$(BUILD)/au_host "$(AU_BUNDLE)"

# i tasti nella finestra del plugin: scorciatoie all'editor, il resto alla DAW
$(BUILD)/keys_test: tests/keys_test.mm plugin/ui/WebEditor.mm $(CORE_OBJ) $(ENGINE_OBJ) | $(BUILD)
	$(PLUG_CXX) -fobjc-arc -DCORISTA_UI_SUFFIX=_TEST -o $@ tests/keys_test.mm $(CORE_OBJ) $(ENGINE_OBJ) $(PLUG_FW)
.PHONY: keys-test
keys-test: $(BUILD)/keys_test
	./$(BUILD)/keys_test

# app autonoma: il servizio (stesso nucleo del plugin) e il pacchetto Electron con la stessa interfaccia
APP_OBJ := $(CORE_OBJ) $(ENGINE_OBJ)
$(BUILD)/coristad: tools/coristad.cpp $(APP_OBJ) $(CORE_HDR) | $(BUILD)
	$(PLUG_CXX) -Wall -Wextra -fobjc-arc -o $@ tools/coristad.cpp -x none $(APP_OBJ) -framework AudioToolbox -framework AudioUnit -framework CoreAudio -framework CoreFoundation -framework Foundation -framework AppKit
ELECTRON := ../VIXER/FCP-VIXER-app/node_modules/electron/dist/Electron.app/Contents/MacOS/Electron
.PHONY: app app-test
app: $(BUILD)/coristad
	cd app && ELECTRON_NO_ASAR=1 ELECTRON_RUN_AS_NODE=1 ../$(ELECTRON) scripts/eb.js --mac dir --universal
app-test: $(BUILD)/coristad
	python3 -I tests/app_test.py $(BUILD)/coristad

# installer .pkg (Apple Silicon e Intel) con app, plugin, leggimi e FCP Factory
.PHONY: pkg
pkg: plugins app
	installer/build-pkg.sh $(shell sed -n 's/.*kCoristaVersion = "\([^"]*\)".*/\1/p' plugin/core/CoristaCore.h)
