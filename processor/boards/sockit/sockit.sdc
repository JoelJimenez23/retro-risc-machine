# ---------------------------------------------------------------------------
# Restricciones de tiempo — Retro RISC Machine en la Arrow SoCKit
# (idénticas a las de la DE1-SoC salvo el nombre del pin de reloj)
# ---------------------------------------------------------------------------

# Reloj de placa: 50 MHz.
create_clock -name OSC_50_B3B -period 20.000 [get_ports OSC_50_B3B]

# clk25: el biestable que divide entre 2 dentro de sockit_top. Todo el SoC
# (CPU, GPU, VGA) cuelga de aquí, así que este es el reloj que tiene que cerrar
# tiempos a 40 ns.
create_generated_clock -name clk25 -source [get_ports OSC_50_B3B] -divide_by 2 \
    [get_registers {clk25}]

# El reloj que sale al DAC de vídeo es clk25 invertido.
create_generated_clock -name VGA_CLK -source [get_registers {clk25}] -invert \
    [get_ports VGA_CLK]

derive_clock_uncertainty

# --- Entradas asíncronas -----------------------------------------------------
# Pulsadores e interruptores los mueve una persona; KEY[0] ya entra por un
# sincronizador de dos biestables dentro del wrapper.
set_false_path -from [get_ports {KEY[*]}] -to [all_registers]
set_false_path -from [get_ports {SW[*]}]  -to [all_registers]

# --- Salidas ----------------------------------------------------------------
# LEDs: puramente visuales.
set_false_path -from [all_registers] -to [get_ports {LED[*]}]

# Vídeo: el ADV7123 muestrea a 25 MHz (40 ns de periodo). Con VGA_CLK invertido
# los datos llegan medio periodo (20 ns) antes de su flanco de muestreo, así que
# el margen es enorme; se declaran false path para que el Timing Analyzer no
# invente violaciones sobre un reloj generado por biestable.
set_false_path -from [all_registers] -to [get_ports {VGA_R[*] VGA_G[*] VGA_B[*]}]
set_false_path -from [all_registers] -to [get_ports {VGA_HS VGA_VS VGA_BLANK_n VGA_SYNC_n}]
