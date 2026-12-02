# Convenience targets. Firmware itself is built by your STM32CubeIDE project (see README).
#   make test   PC tests: ADC simulation + client/firmware e2e
#   make arm    ARM compile + link check of the CM7 module
#   make server run the firmware-on-PC server for client development
.PHONY: test arm server clean
test:
	$(MAKE) -C test test
arm:
	tools/ci/build_arm.sh
server:
	$(MAKE) -C test host_server && ./test/host_server
clean:
	$(MAKE) -C test clean
	rm -rf build
