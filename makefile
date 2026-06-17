
.PHONY: all build init longin

build:
	@cmake -G Ninja -B build && cmake --build build

longin:
	@./build/yogi longin