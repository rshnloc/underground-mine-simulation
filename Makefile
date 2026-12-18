.PHONY: all geology engine dashboard-build test run-engine run-dashboard clean

all: geology engine dashboard-build

geology:
	python3 python/geology/generate_model.py

engine:
	$(MAKE) -C engine -j4

dashboard-build:
	cd dashboard && npm install && npm run build

test: engine
	python3 -m unittest discover -s python/tests -p "test_*.py" -v

run-engine: engine
	./engine/mine_engine --data-dir data --port 8080

run-dashboard:
	cd dashboard && npm run dev

clean:
	$(MAKE) -C engine clean
	rm -rf dashboard/dist
