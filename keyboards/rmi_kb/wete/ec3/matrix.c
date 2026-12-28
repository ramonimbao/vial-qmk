/* Copyright 2023 Cipulot
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include "matrix.h"
#include "debug.h"
#include "quantum.h"
#include "analog.h"
#include "atomic_util.h"
#include "print.h"

#ifndef LOW_THRESHOLD
#    define LOW_THRESHOLD 350
#endif

#ifndef HIGH_THRESHOLD
#    define HIGH_THRESHOLD 450
#endif

/* matrix state(1:on, 0:off) */
extern matrix_row_t raw_matrix[MATRIX_ROWS]; // raw values
extern matrix_row_t matrix[MATRIX_ROWS];     // debounced values
static matrix_row_t last_matrix[MATRIX_ROWS];

uint32_t row_pins[] = MATRIX_ROW_PINS;
uint32_t col_channels[] = MATRIX_COL_CHANNELS;
uint32_t mux_sel_pins[] = MUX_SEL_PINS;

// clang-format off
const uint16_t low_threshold[MATRIX_ROWS][MATRIX_COLS] = {
    { 450, 450, 450, 450, 450, 450, 450, 450, 450, 450, 450, 450, 450, 450, 450, 450 }, \
    { 450, 450, 450, 450, 450, 450, 450, 450, 450, 450, 450, 450, 450, 450, 450, 450 }, \
    { 450, 450, 450, 450, 450, 450, 450, 450, 450, 450, 450, 450, 450, 450, 450, 450 }, \
    { 450, 450, 450, 450, 450, 450, 450, 450, 450, 450, 450, 450, 450, 450, 450, 450 }, \
    { 450, 450, 450, 450, 450, 450, 450, 450, 450, 450, 450, 450, 450, 450, 450, 450 }, \
    { 450, 450, 450, 450, 450, 450, 450, 450, 450, 450, 450, 450, 450, 450, 450, 450 }, \
    { 450, 450, 450, 450, 450, 450, 450, 450, 450, 450, 450, 450, 450, 450, 450, 450 }  \
};
const uint16_t high_threshold[MATRIX_ROWS][MATRIX_COLS] = {
    { 350, 350, 350, 350, 350, 350, 350, 350, 350, 350, 350, 350, 350, 350, 350, 350 }, \
    { 350, 350, 350, 350, 350, 350, 350, 350, 350, 350, 350, 350, 350, 350, 350, 350 }, \
    { 350, 350, 350, 350, 350, 350, 350, 350, 350, 350, 350, 350, 350, 350, 350, 350 }, \
    { 350, 350, 350, 350, 350, 350, 350, 350, 350, 350, 350, 350, 350, 350, 350, 350 }, \
    { 350, 350, 350, 350, 350, 350, 350, 350, 350, 350, 350, 350, 350, 350, 350, 350 }, \
    { 350, 350, 350, 350, 350, 350, 350, 350, 350, 350, 350, 350, 350, 350, 350, 350 }, \
    { 350, 350, 350, 350, 350, 350, 350, 350, 350, 350, 350, 350, 350, 350, 350, 350 }  \
};
// clang-format on

void matrix_init_custom(void) {
    // Set row pins to LOW
    for (uint8_t row = 0; row < MATRIX_ROWS; row++) {
        setPinOutput(row_pins[row]);
        writePinLow(row_pins[row]);
    }

    // Disable output on multiplexers
    setPinOutput(APLEX_EN_PIN_0);
    writePinLow(APLEX_EN_PIN_0);
    setPinOutput(APLEX_EN_PIN_1);
    writePinLow(APLEX_EN_PIN_1);

    // Set multiplexer selection pins to LOW
    for (uint8_t i = 0; i < 3; i++) {
        setPinOutput(mux_sel_pins[i]);
        writePinLow(mux_sel_pins[i]);
    }

    // Set analog read pin high
    setPinInputHigh(ANALOG_PORT);

    // Set drain pin to high Z
    setPinInput(DISCHARGE_PIN);
}

bool matrix_scan_custom(matrix_row_t current_matrix[]) {
    bool changed = false;

    for (uint8_t row = 0; row < MATRIX_ROWS; row++) {
        // Store last data
        last_matrix[row] = current_matrix[row];

        for (uint8_t col = 0; col < MATRIX_COLS; col++) {
            wait_us(5);

            // Set row to HIGH
            writePinHigh(row_pins[row]);

            // Float drain pin
            setPinInput(DISCHARGE_PIN);

            uint16_t value;

            ATOMIC_BLOCK_FORCEON {
                // Select multiplexer lines
                writePin(mux_sel_pins[0], col_channels[col] & 1);
                writePin(mux_sel_pins[1], col_channels[col] & 2);
                writePin(mux_sel_pins[2], col_channels[col] & 4);

                // Enable output
                if (col < 8) {
                    writePinLow(APLEX_EN_PIN_0);
                    writePinHigh(APLEX_EN_PIN_1);
                } else {
                    writePinLow(APLEX_EN_PIN_1);
                    writePinHigh(APLEX_EN_PIN_0);
                }

                value = analogReadPin(ANALOG_PORT);

                wait_us(5);
                writePinLow(row_pins[row]);
            }

            // Disable output on mux
            writePinLow(APLEX_EN_PIN_0);
            writePinLow(APLEX_EN_PIN_1);

            // Ground drain pin
            setPinOutput(DISCHARGE_PIN);
            writePinLow(DISCHARGE_PIN);

            if (value <= low_threshold[row][col]) {
                current_matrix[row] &= ~(MATRIX_ROW_SHIFTER << col);
            } else if (value >= high_threshold[row][col]) {
                current_matrix[row] |= (MATRIX_ROW_SHIFTER << col);
            }
        }
    }

    for (uint8_t row = 0; row < MATRIX_ROWS; row++) {
        if (last_matrix[row] != current_matrix[row]) {
            changed = true;
        }
    }

    return changed;
}
