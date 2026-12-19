.PHONY: all test run package pak-sprites pak-sample pak-definitions
all:
	./tools/build.sh
test:
	./tools/test.sh
run:
	open "build/Simutrans Pak 3D.app"
package:
	python3 tools/package_macos.py
pak-sprites: all
pak-sample:
	python3 tools/package_pak_migration_sample.py
pak-definitions:
	python3 tools/package_display_rules.py
