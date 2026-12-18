.PHONY: all run test install clean
all:
	$(MAKE) -C ../native spc
run: all
	./sparkide
test: all
	$(MAKE) -C ../native test-spc
	python3 test.py -v
install: all
	python3 install.py
clean:
	$(MAKE) -C ../native clean
