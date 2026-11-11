#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
test_build=$(mktemp -d /tmp/betlem-core.XXXXXX)
trap 'rm -rf "$test_build"' EXIT
c++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -I main main/relay_core.cpp tests/relay_core_test.cpp -o "$test_build/core"
"$test_build/core"
cc -std=c99 -Wall -Wextra -Wno-deprecated-declarations -fsanitize=address,undefined -I components/json -c components/json/cJSON.c -o "$test_build/cJSON.o"
c++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -I main -I components/json main/bank_protocol.cpp tests/bank_protocol_test.cpp "$test_build/cJSON.o" -o "$test_build/bank"
"$test_build/bank"
printf 'relay_core and bank_protocol: all assertions passed\n'

c++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -I main main/settings_core.cpp tests/settings_core_test.cpp -o "$test_build/settings"
"$test_build/settings"
printf "settings_core: all assertions passed\n"

if [ "$(uname)" = Darwin ]; then
    c++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -I main main/password_kdf.cpp tests/password_kdf_test.cpp -o "$test_build/kdf"
    "$test_build/kdf"
    printf 'password_kdf: PBKDF2 known vectors passed\n'
fi

c++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -I main main/board_state.cpp tests/board_state_test.cpp -o "$test_build/board"
"$test_build/board"
printf 'board_state: BOOT hold and RGB states passed\n'

if [ "$(uname)" = Darwin ]; then
    c++ -std=c++17 -Wall -Wextra -Werror -Wno-deprecated-declarations -fsanitize=address,undefined -I main main/password_kdf.cpp tests/prepared_hmac_test.cpp -o "$test_build/prepared-hmac"
    "$test_build/prepared-hmac"
    printf 'prepared_hmac: RFC 4231 and PBKDF2 compatibility passed\n'
fi

c++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -I main main/clock_core.cpp tests/clock_core_test.cpp -o "$test_build/clock"
"$test_build/clock"
printf 'clock_core: Prague winter/summer and both DST transitions passed\n'

c++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -I main main/lighting_core.cpp tests/lighting_core_test.cpp -o "$test_build/lights"
"$test_build/lights"
printf 'lighting_core: schedule, 18 pins, effects, fades and timed preview passed\n'
