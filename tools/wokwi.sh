#!/bin/sh
# Run from any directory. Credentials are inherited from the environment, never echoed.
set -eu
project_root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$project_root/firmware"
command=${1:-test}
if [ "$#" -gt 0 ]; then shift; fi
case "$command" in
  build)
    if [ -z "${IDF_PATH:-}" ] || [ ! -f "$IDF_PATH/tools/idf.py" ]; then
      echo 'Activate ESP-IDF 6.0.2 before running tools/wokwi.sh build.' >&2
      exit 1
    fi
    export IDF_COMPONENT_MANAGER=0
    idf_python=${IDF_PYTHON_ENV_PATH:+$IDF_PYTHON_ENV_PATH/bin/python}
    "${idf_python:-python3}" "$IDF_PATH/tools/idf.py" -B build-wokwi -D SDKCONFIG="$PWD/sdkconfig.wokwi" \
      -D 'SDKCONFIG_DEFAULTS=sdkconfig.defaults;wokwi/sdkconfig.defaults' build "$@"
    ;;
  lint)
    wokwi-cli lint "$@" .
    ;;
  test)
    if [ ! -f build-wokwi/flasher_args.json ]; then
      echo 'Build first: tools/wokwi.sh build' >&2; exit 1
    fi
    mkdir -p wokwi-artifacts
    wokwi-cli . --timeout 45000 --scenario wokwi/boot.test.yaml \
      --fail-text 'Guru Meditation' --serial-log-file wokwi-artifacts/boot.log "$@"
    ;;
  run)
    wokwi-cli . --timeout 0 --interactive "$@"
    ;;
  *)
    echo 'Usage: tools/wokwi.sh build|lint|test|run [extra arguments]' >&2
    exit 2
    ;;
esac
