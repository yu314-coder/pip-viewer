CXX ?= c++
TARGET := pypi_tracker
APP_NAME := PyPI Download Tracker
APP := $(APP_NAME).app
APP_CONTENTS := $(APP)/Contents
APP_MACOS := $(APP_CONTENTS)/MacOS
APP_RESOURCES := $(APP_CONTENTS)/Resources

CXXFLAGS := -std=c++17 -O2 -Wall -Wextra -DWEBVIEW_COCOA=1
LDFLAGS := -framework WebKit -framework Cocoa -framework CoreGraphics -framework UniformTypeIdentifiers -ldl $(shell curl-config --libs)

all: $(TARGET)

$(TARGET): main.cpp webview.h
	$(CXX) $(CXXFLAGS) main.cpp $(LDFLAGS) -o $(TARGET)

run: $(TARGET)
	./$(TARGET)

app: $(TARGET)
	rm -rf "$(APP)"
	mkdir -p "$(APP_MACOS)" "$(APP_RESOURCES)"
	cp "$(TARGET)" "$(APP_MACOS)/$(TARGET)"
	cp -R web "$(APP_RESOURCES)/web"
	printf '%s\n' \
		'<?xml version="1.0" encoding="UTF-8"?>' \
		'<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">' \
		'<plist version="1.0">' \
		'<dict>' \
		'  <key>CFBundleDevelopmentRegion</key>' \
		'  <string>en</string>' \
		'  <key>CFBundleExecutable</key>' \
		'  <string>$(TARGET)</string>' \
		'  <key>CFBundleIdentifier</key>' \
		'  <string>local.pypi-download-tracker</string>' \
		'  <key>CFBundleInfoDictionaryVersion</key>' \
		'  <string>6.0</string>' \
		'  <key>CFBundleName</key>' \
		'  <string>$(APP_NAME)</string>' \
		'  <key>CFBundlePackageType</key>' \
		'  <string>APPL</string>' \
		'  <key>CFBundleShortVersionString</key>' \
		'  <string>1.0.0</string>' \
		'  <key>CFBundleVersion</key>' \
		'  <string>1</string>' \
		'  <key>LSMinimumSystemVersion</key>' \
		'  <string>11.0</string>' \
		'  <key>NSHighResolutionCapable</key>' \
		'  <true/>' \
		'</dict>' \
		'</plist>' \
		> "$(APP_CONTENTS)/Info.plist"
	@if command -v codesign >/dev/null 2>&1; then codesign --force --deep --sign - "$(APP)" >/dev/null; fi

clean:
	rm -f $(TARGET)
	rm -rf "$(APP)"

.PHONY: all run app clean
