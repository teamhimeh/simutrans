# Automated Tests for Simutrans OTRP

This directory contains automated test scripts for Simutrans OTRP.

## Prerequisites

1. Build the Simutrans executable (`sim` or `sim.exe`)
2. Extract the test base environment:
   ```
   unzip tests/simutrans-test-base.zip -d /path/to/test-base
   ```
3. Copy the current common scripts over the extracted ones, as CI does (run from
   the repository root; WORKDIR is the extracted `simutrans-test-base` folder):
   ```
   cp -r simutrans/script/. /path/to/test-base/simutrans-test-base/script/
   ```

## Running Tests Locally

### macOS / Linux

```bash
# Run all tests
WORKDIR=/path/to/simutrans-test-base SIM_BINARY=./sim tests/run-automated-tests.sh

# Run a single test function
WORKDIR=/path/to/simutrans-test-base SIM_BINARY=./sim tests/run-automated-tests.sh test_label
WORKDIR=/path/to/simutrans-test-base SIM_BINARY=./sim tests/run-automated-tests.sh test_building_build_house_random
```

The script automatically copies the latest test files from `tests/automated-tests/`
to the WORKDIR scenario directory before running.

### Environment Variables

- `WORKDIR`: Path to the extracted simutrans-test-base directory (required)
- `SIM_BINARY`: Path to the Simutrans executable (default: ../sim)

### Example

```bash
# Extract test base to your home directory
unzip tests/simutrans-test-base.zip -d ~/
cp -r simutrans/script/. ~/simutrans-test-base/script/

# Run all tests
WORKDIR=~/simutrans-test-base SIM_BINARY=./sim tests/run-automated-tests.sh

# Run a single test function
WORKDIR=~/simutrans-test-base SIM_BINARY=./sim tests/run-automated-tests.sh test_label
```

## Expected Output

The test runner will:
- Start Simutrans with the automated test scenario
- Monitor test execution with progress updates
- Display test results (SUCCESS or FAILURE)
- Exit with code 0 on success, 1 on failure

Each test ends with `✓ PASSED`, or with `✗ FAILED` followed by the last 30 lines
of the scenario log and of the game output. A run of all tests ends with a summary:

```
Tests completed: <number> total, 0 failed
Result: SUCCESS
```

On failure it shows `Result: FAILURE` and the names of the failed tests.

## CI/CD Integration

Tests are automatically run on GitHub Actions for all pull requests.

### How CI Tests Work

1. **Build Job**: Compiles the Simutrans binary and bundles dependencies
2. **List Tests Job**: Takes the test functions listed in `all_tests` and deals them out into batches of at most 20
3. **Test Jobs**: Each batch runs in a separate parallel job
   - Within each batch, tests run sequentially but in isolated game instances
   - This reduces CI resource usage while maintaining test independence

The tests are dealt out in turn (round-robin), not cut into contiguous slices, so
that the slow tests, which are next to each other in `all_tests.nut`, are spread
over the batches. Example: If there are 45 tests, there are 3 batches:
- Batch 1: Tests 1, 4, 7, ..., 43
- Batch 2: Tests 2, 5, 8, ..., 44
- Batch 3: Tests 3, 6, 9, ..., 45

See `.github/workflows/otrp-automated-tests.yml` for the workflow configuration.

## Test Structure

- `automated-tests/` - Test scenarios and scripts
  - `scenario.nut` - Main test scenario script
  - `all_tests.nut` - Test suite definitions
  - `test_helpers.nut` - Helper functions
  - `tests/` - Individual test cases
- `run-automated-tests.sh` - Test runner script
- `simutrans-test-base.zip` - Test environment (pak files, fonts, etc.)

## Aircraft convoys in the tests

A saved map keeps its own `max_air_convoi_length`, and `config/simuconf.tab` of a pak set only
applies to new maps. So the map of the tests, `automated-tests/empty-16x16.sve`, is saved with the
value 8. To change it, either save that map again from a game with the wanted value, or patch it:
decompress it with gzip, change the value in the settings block and compress it again (the value
is a single byte; find it by comparing with a map which differs only in this setting).

The aircraft which can be coupled are made only for the tests (sources in `test-aircraft/`).
To rebuild their pak, run in that directory

    makeobj pak64 vehicle.test_copters.pak test_copters.dat

and replace `simutrans-test-base/pak/vehicle.test_copters.pak` in `simutrans-test-base.zip`.

## Unit test for script save names

`world.save_game()` validates the name with `utils/save_filename.cc`. That validator has its own
test that needs no pakset and no game executable:

    python tests/test_save_name.py --cxx g++

The game-side behavior (returned error strings, written files) is covered by
`tests/automated-tests/tests/test_save_game.nut`; it writes to `save/` of the working directory.

## Unit test for MCP JSON strings

The MCP server resolves JSON string escapes (including `\uXXXX`) with `utils/json_unescape.h`.
Its test needs no pakset and no game executable:

    python tests/test_json_unescape.py --cxx g++
