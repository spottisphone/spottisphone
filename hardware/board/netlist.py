"""Spottisphone carrier rev B: the circuit as data (source of truth for the schematic, BOM and board build).

Each component: ref, value, footprint (KiCad library id, to confirm when KiCad is installed), lcsc (part number,
"" = pick from JLCPCB's basic library at BOM time), and pins {pad number: net}. Unlisted pads are not connected.
Pin numbers come from the datasheets read on 15 Nov 2026 (see circuit.md for the source of each).
Run: python3 netlist.py  -> prints a check (every net has at least two pins, no pin on two nets) and the GPIO map.
"""

C = []  # components


def part(ref, value, footprint, pins, lcsc="", note=""):
    C.append(dict(ref=ref, value=value, footprint=footprint, pins=pins, lcsc=lcsc, note=note))


R0402, C0402, C0603, C0805, C1206 = ("Resistor_SMD:R_0402_1005Metric", "Capacitor_SMD:C_0402_1005Metric",
                                     "Capacitor_SMD:C_0603_1608Metric", "Capacitor_SMD:C_0805_2012Metric",
                                     "Capacitor_SMD:C_1206_3216Metric")
FB0603 = "Inductor_SMD:L_0603_1608Metric"
SOT23, SOT23_5, SOT23_6 = ("Package_TO_SOT_SMD:SOT-23", "Package_TO_SOT_SMD:SOT-23-5", "Package_TO_SOT_SMD:SOT-23-6")


def R(ref, value, a, b, note=""): part(ref, value, R0402, {"1": a, "2": b}, note=note)
def Cap(ref, value, a, b, fp=C0402, note=""): part(ref, value, fp, {"1": a, "2": b}, note=note)


# ---------------------------------------------------------------------------------------------------------
# Power in: line cord (J1) through reverse-polarity P-MOSFET; USB-C VBUS through a Schottky (bench/flashing)
part("J1", "PWR 5V (GH 2-pin)", "Connector_JST:JST_GH_SM02B-GHS-TB_1x02-1MP_P1.25mm_Horizontal",
     {"1": "V5_CORD", "2": "GND", "MP": "GND"}, lcsc="C54582897",
     note="XYECONN XY-SM02B-GHS-TB, a copy of JST SM02B-GHS-TB (JST's own C189893: 3 in stock, pre-order, 15 Nov)")
part("Q1", "AO3401A", SOT23, {"1": "GND", "2": "V5", "3": "V5_CORD"}, lcsc="C15127",
     note="P-MOSFET reverse-polarity guard: G=1 to GND, S=2 load side, D=3 cord side (body diode conducts first)")
part("D1", "B5819W", "Diode_SMD:D_SOD-123", {"1": "V5", "2": "VBUS"}, lcsc="C8598",
     note="Schottky VBUS->V5 (K=1, A=2); stops the cord's charger back-feeding the Mac")
part("D2", "TVS 5V (SOD-323)", "Diode_SMD:D_SOD-323", {"1": "V5", "2": "GND"}, lcsc="",
     note="Unidirectional 5 V TVS on V5 (K=1): Prisemi PTVSHC3D5VU. Clamps fast spikes only (breaks down ~7.5 V, clamps 15.5 V)")
part("C1", "470uF 6.3V polymer tantalum", "Capacitor_Tantalum_SMD:CP_EIA-7343-31_Kemet-D", {"1": "V5", "2": "GND"}, lcsc="",
     note="Long-life polymer bulk for cord drop during Wi-Fi bursts and bell pulses (issue 14); KEMET T520D477M006ATE030, 3.1 mm tall")
Cap("C2", "10uF 10V", "V5", "GND", C0603)
R("R1", "100k", "V5", "V5_SENSE", note="V5 monitor divider top")
R("R2", "47k", "V5_SENSE", "GND", note="5.0 V -> 1.60 V at IO10")
Cap("C3", "100nF", "V5_SENSE", "GND")

# 3.3 V regulator (AP2112K-3.3, SOT-23-5: 1 VIN, 2 GND, 3 EN, 4 NC, 5 VOUT; 1uF in/out minimum)
part("U2", "AP2112K-3.3TRG1", SOT23_5, {"1": "V5", "2": "GND", "3": "V5", "5": "V3V3"}, lcsc="C51118")
Cap("C4", "1uF", "V5", "GND")
Cap("C5", "22uF 6.3V", "V3V3", "GND", C0603, note="ESP32 module bulk (datasheet fig. 9-1: 22uF + 0.1uF); 0603 to fit beside the module")
Cap("C6", "100nF", "V3V3", "GND")

# ---------------------------------------------------------------------------------------------------------
# USB-C for flashing and bench power (HRO TYPE-C-31-M-12), ESD (USBLC6-2SC6: 1 IO1, 2 GND, 3 IO2, 4 IO2, 5 VBUS, 6 IO1)
part("J2", "USB-C", "Connector_USB:USB_C_Receptacle_HRO_TYPE-C-31-M-12",
     {"A1": "GND", "B12": "GND", "B1": "GND", "A12": "GND", "A4": "VBUS", "B9": "VBUS", "B4": "VBUS", "A9": "VBUS",
      "A5": "CC1", "B5": "CC2", "A6": "USB_DP", "B6": "USB_DP", "A7": "USB_DN", "B7": "USB_DN", "SH": "GND"},
     lcsc="C165948")
R("R3", "5.1k", "CC1", "GND", note="Rd: lets a USB-C host/charger switch VBUS on")
R("R4", "5.1k", "CC2", "GND")
part("U3", "USBLC6-2SC6", SOT23_6, {"1": "USB_DN", "2": "GND", "3": "USB_DP", "4": "USB_DP_ESP", "5": "VBUS",
                                    "6": "USB_DN_ESP"}, lcsc="C7519",
     note="Pin pairs 1-6 and 3-4 are pass-through; connector side 1/3, chip side 6/4")

# ---------------------------------------------------------------------------------------------------------
# ESP32-S3-WROOM-1U-N16R8 (datasheet table 3-1). IO35-37 used by octal PSRAM; IO3/45/46 strapping: left free.
GPIO = {  # module pad: net. Pins chosen next to the circuit each one serves (15 Nov, layout).
    "1": "GND", "2": "V3V3", "3": "EN", "40": "GND", "41": "GND",
    # left side, beside the inputs connector J6
    "4": "HOOK",            # IO4
    "5": "DIAL_PULSE",      # IO5
    "6": "DIAL_ON",         # IO6  dial off-normal
    "7": "BUTTON",          # IO7
    # left side: earpiece amp and USB, as rev A
    "8": "I2S_BCLK_ESP",    # IO15
    "9": "I2S_LRC_ESP",     # IO16
    "10": "I2S_DIN_ESP",    # IO17
    "11": "AMP_SD",         # IO18
    "13": "USB_DN_ESP",     # IO19 USB D-
    "14": "USB_DP_ESP",     # IO20 USB D+
    # bottom edge: mic and 5 V monitor (ADC1, left end, beside the mic), bell controls (middle)
    "17": "MIC_ADC",        # IO9  ADC1_CH8
    "18": "V5_SENSE",     # IO10 ADC1_CH9
    "19": "BOOST_EN",       # IO11
    "20": "BELL_IN1",       # IO12
    "21": "BELL_IN2",       # IO13
    "23": "SPARE_IO21",     # IO21 test pad
    # right side
    "27": "BOOT",           # IO0
    "31": "BELL_FAULT",     # IO38 DRV8833 nFAULT
    "33": "LED_R",          # IO40 (as rev A)
    "34": "LED_G",          # IO41 (as rev A)
    "35": "LED_B",          # IO42 (as rev A)
    "36": "RXD0",           # IO44 test pad
    "37": "TXD0",           # IO43 test pad
}
part("U1", "ESP32-S3-WROOM-1U-N16R8", "RF_Module:ESP32-S3-WROOM-1U", GPIO, lcsc="C3013946")
R("R5", "10k", "V3V3", "EN", note="EN RC: 10k + 1uF (datasheet section 9)")
Cap("C7", "1uF", "EN", "GND")
part("SW1", "RESET", "Button_Switch_SMD:SW_Push_1P1T_NO_CK_KMR2", {"1": "EN", "2": "GND"}, lcsc="",
     note="CK KMR2-style 4.2 x 2.8 mm, 1.9 mm tall")
R("R6", "10k", "V3V3", "BOOT")
part("SW2", "BOOT", "Button_Switch_SMD:SW_Push_1P1T_NO_CK_KMR2", {"1": "BOOT", "2": "GND"}, lcsc="")
for ref, net in (("TP1", "TXD0"), ("TP2", "RXD0"), ("TP3", "GND"), ("TP4", "V3V3"), ("TP5", "SPARE_IO21")):
    part(ref, net, "TestPoint:TestPoint_Pad_D1.0mm", {"1": net})

# ---------------------------------------------------------------------------------------------------------
# Earpiece amp MAX98357AETE+ (TQFN-16): 1 DIN, 2 GAIN_SLOT, 3/11/15 GND, 4 SD_MODE, 7/8 VDD, 9 OUTP, 10 OUTN,
# 14 LRCLK, 16 BCLK, 5/6/12/13 NC, EP to ground (thermal). VDD 2.5-5.5 V; bypass 0.1uF + 10uF.
part("U4", "MAX98357AETE+T", "Package_DFN_QFN:TQFN-16-1EP_3x3mm_P0.5mm_EP1.23x1.23mm_ThermalVias",
     {"1": "I2S_DIN", "2": "AMP_GAIN", "3": "GND", "4": "AMP_SDMODE", "7": "V5", "8": "V5", "9": "AMP_OUTP",
      "10": "AMP_OUTN", "11": "GND", "14": "I2S_LRC", "15": "GND", "16": "I2S_BCLK", "17": "GND"}, lcsc="C910544")
for ref, sig in (("R50", "BCLK"), ("R51", "LRC"), ("R52", "DIN")):
    R(ref, "33", f"I2S_{sig}_ESP", f"I2S_{sig}", note="Slows the clock edges that put a tone into the mic (issue 23)")
R("R7", "1k", "AMP_SD", "AMP_SDMODE", note="GPIO high (3.3 V > 1.4 V trip) = left channel, low = shutdown, as rev A")
part("JP1", "GAIN 9dB (open) / 12dB (GND) / 6dB (VDD)", "Jumper:SolderJumper-3_P1.3mm_Open_Pad1.0x1.5mm",
     {"1": "GND", "2": "AMP_GAIN", "3": "V5"}, note="Open by default = 9 dB (datasheet table 8)")
Cap("C8", "10uF 10V", "V5", "GND", C0603)
Cap("C9", "100nF", "V5", "GND")
part("FB1", "600R@100MHz", FB0603, {"1": "AMP_OUTP", "2": "EAR_P"}, note="EMI filter: the handset cord also carries the mic pair")
part("FB2", "600R@100MHz", FB0603, {"1": "AMP_OUTN", "2": "EAR_N"})
Cap("C10", "470pF", "EAR_P", "GND")
Cap("C11", "470pF", "EAR_N", "GND")

# ---------------------------------------------------------------------------------------------------------
# Mic amp MAX9814ETD+ (TDFN-14): 1 CT, 2 SHDN, 3 CG, 4/11 NC->GND, 5 VDD, 6 MICOUT, 7 GND, 8 MICIN, 9 A/R,
# 10 GAIN, 12 BIAS, 13 MICBIAS, 14 TH, EP GND. Supply filtered from 3V3 (issue 24). SHDN (pin 2, a logic input that
# only has to sit high) goes to plain 3V3: on the board, VDD (pin 5) and SHDN are on the same side with CG and GND
# between them, so joining them would trap CG (15 Nov layout). The chip's supply current all flows through VDD.
part("FB3", "600R@100MHz", FB0603, {"1": "V3V3", "2": "VMIC"}, note="Mic-amp supply filter (issue 24)")
Cap("C12", "10uF 10V", "VMIC", "GND", C0603)
Cap("C13", "100nF", "VMIC", "GND")
part("U5", "MAX9814ETD+T", "Package_DFN_QFN:TDFN-14-1EP_3x3mm_P0.4mm_EP1.78x2.35mm_ThermalVias",
     {"1": "MIC_CT", "2": "V3V3", "3": "MIC_CG", "4": "GND", "5": "VMIC", "6": "MIC_OUT", "7": "GND", "8": "MIC_IN",
      "9": "MIC_AR", "10": "MIC_GAIN", "11": "GND", "12": "MIC_BIASCAP", "13": "MICBIAS", "14": "MIC_TH",
      "15": "GND"}, lcsc="C41714")
Cap("C14", "470nF", "MIC_CT", "GND", note="Attack 1.1 ms; release 4.4 s at A/R open (datasheet table 1)")
Cap("C15", "2.2uF", "MIC_CG", "GND", C0603)
Cap("C16", "470nF", "MIC_BIASCAP", "GND")
R("R8", "2.2k", "MICBIAS", "MIC_P", note="Electret bias (datasheet: 2.2k usual; AOM-5024L-HD-F-R rated at 2.2k)")
Cap("C17", "100nF", "MIC_P", "MIC_IN", note="CIN")
R("R9", "150k", "MICBIAS", "MIC_TH", note="VTH = 0.4 x MICBIAS = 0.8 V: output limited to 1.6 Vp-p")
R("R10", "100k", "MIC_TH", "GND")
R("R60", "0", "VMIC", "MIC_GAIN", note="Fitted = 40 dB (D5). Remove for 60 dB; remove and bridge JP2 for 50 dB")
part("JP2", "GAIN 50dB (bridge with R60 removed)", "Jumper:SolderJumper-2_P1.3mm_Open_Pad1.0x1.5mm",
     {"1": "MIC_GAIN", "2": "GND"}, note="Open by default")
part("JP3", "A/R 1:4000 (open, default) / 1:500 (GND) / 1:2000 (VDD)", "Jumper:SolderJumper-3_P1.3mm_Open_Pad1.0x1.5mm",
     {"1": "VMIC", "2": "MIC_AR", "3": "GND"})
part("FB4", "600R@100MHz", FB0603, {"1": "MIC_P", "2": "MIC_P_CONN"}, note="RF filter on the mic lead")
Cap("C18", "47pF C0G", "MIC_P_CONN", "GND", note="RF filter at the connector (Wi-Fi bursts on the handset cord)")
# Output: AC-coupled and re-biased to ~1.5 V for the ADC (issue 25)
Cap("C19", "1uF", "MIC_OUT", "MIC_ADC", note="COUT")
# The bias comes from a filtered 3V3 (review 15 Nov): R11 straight off 3V3 put 0.45 x the rail's Wi-Fi ripple on the ADC.
R("R61", "1k", "V3V3", "VBIAS_ADC", note="ADC bias filter: 1k + 10uF, 16 Hz")
Cap("C26", "10uF 10V", "VBIAS_ADC", "GND", C0603)
R("R11", "100k", "VBIAS_ADC", "MIC_ADC")
R("R12", "82k", "MIC_ADC", "GND", note="Bias 1.49 V; with C19 a 3.5 Hz high-pass")
Cap("C20", "100pF C0G", "MIC_ADC", "GND", note="Charge reservoir for the ADC's sample-and-hold. 100 pF, not 1 nF: through C19 it loads the MAX9814's output, which may drive at most 200 pF (datasheet CLOAD_MAX; review 15 Nov)")
# One ground (15 Nov): with a 4-layer board and a solid ground plane, the mic shares the main ground; its parts
# sit together by its connector instead (replaces rev A's separate return, issue 24).

# ---------------------------------------------------------------------------------------------------------
# Bell: MT3608 boost 5 V -> 9.6 V (SOT-23-6: 1 SW, 2 GND, 3 FB, 4 EN, 5 IN, 6 NC; FB 0.6 V; L 4.7-22uH; 22uF in/out)
# Off (EN low) except while ringing (D4, issue 34): then VBELL = V5 minus a diode drop, about 4.7 V.
part("U6", "MT3608", SOT23_6, {"1": "BST_SW", "2": "GND", "3": "BST_FB", "4": "BOOST_EN", "5": "V5"}, lcsc="C84817")
Cap("C21", "22uF 10V", "V5", "GND", C0805)
part("L1", "10uH", "Inductor_SMD:L_Taiyo-Yuden_NR-40xx", {"1": "V5", "2": "BST_SW"}, lcsc="",
     note="4x4 mm shielded, Isat >= 1 A, <= 2 mm tall")
part("D3", "B5819W", "Diode_SMD:D_SOD-123", {"1": "VBELL", "2": "BST_SW"}, lcsc="C8598")
Cap("C22", "22uF 25V", "VBELL", "GND", C1206)
R("R13", "150k", "VBELL", "BST_FB", note="VOUT = 0.6 x (1 + 150k/11k) = 8.8 V: headroom under the DRV8833's 10.8 V for the coil's kick at each reversal (review 15 Nov)")
R("R14", "11k", "BST_FB", "GND")
R("R15", "100k", "BOOST_EN", "GND", note="Boost off at reset and boot")

# DRV8833PWP (HTSSOP-16): 1 nSLEEP, 2 AOUT1, 3 AISEN, 4 AOUT2, 5 BOUT2, 6 BISEN, 7 BOUT1, 8 nFAULT, 9 BIN1,
# 10 BIN2, 11 VCP (10nF to VM), 12 VM (10uF), 13 GND, 14 VINT (2.2uF), 15 AIN2, 16 AIN1, PowerPAD GND.
part("U7", "DRV8833PWPR", "Package_SO:HTSSOP-16-1EP_4.4x5mm_P0.65mm_EP3.4x5mm_Mask2.46x2.31mm_ThermalVias",
     {"1": "BELL_SLEEP", "2": "BELL_A", "3": "GND", "4": "BELL_B", "6": "GND", "8": "BELL_FAULT", "9": "GND",
      "10": "GND", "11": "DRV_VCP", "12": "VBELL", "13": "GND", "14": "DRV_VINT", "15": "BELL_IN2", "16": "BELL_IN1",
      "17": "GND"}, lcsc="C50506", note="Channel A only; B inputs grounded, B outputs open")
R("R16", "10k", "V3V3", "BELL_SLEEP", note="Always awake")
R("R17", "10k", "V3V3", "BELL_FAULT", note="nFAULT is open-drain")
Cap("C23", "10nF 25V", "DRV_VCP", "VBELL")
Cap("C24", "10uF 25V", "VBELL", "GND", C0805)
Cap("C25", "2.2uF", "DRV_VINT", "GND", C0603)
part("J3", "BELL (GH 3-pin)", "Connector_JST:JST_GH_SM03B-GHS-TB_1x03-1MP_P1.25mm_Horizontal",
     {"1": "BELL_A", "3": "BELL_B", "MP": "GND"}, lcsc="C514175")

# ---------------------------------------------------------------------------------------------------------
# Handset: mic pair + earpiece pair (D6: 4-core cords)
part("J4", "HANDSET (GH 4-pin)", "Connector_JST:JST_GH_SM04B-GHS-TB_1x04-1MP_P1.25mm_Horizontal",
     {"1": "MIC_P_CONN", "2": "GND", "3": "EAR_P", "4": "EAR_N", "MP": "GND"}, lcsc="C189895")

# ---------------------------------------------------------------------------------------------------------
# LED: common-anode RGB (anode +5 V), each cathode switched by an AO3400A (G=1, S=2, D=3). 330/220 R as rev A.
part("J5", "LED (GH 5-pin)", "Connector_JST:JST_GH_SM05B-GHS-TB_1x05-1MP_P1.25mm_Horizontal",
     {"1": "V5", "2": "LED_RK", "3": "LED_GK", "4": "LED_BK", "MP": "GND"}, lcsc="C189896")
for col, rv, q, rg, rp in (("R", "330", "Q2", "R18", "R19"), ("G", "220", "Q3", "R20", "R21"), ("B", "220", "Q4", "R22", "R23")):
    part(q, "AO3400A", SOT23, {"1": f"LED_{col}_G", "2": "GND", "3": f"LED_{col}_D"}, lcsc="C20917")
    R(rg, "100", f"LED_{col}", f"LED_{col}_G")
    R(rp, "100k", f"LED_{col}_G", "GND", note="Off at reset")
    part(f"RL{col}", rv, "Resistor_SMD:R_0603_1608Metric", {"1": f"LED_{col}K", "2": f"LED_{col}_D"},
         note="About 9 mA from 5 V")

# ---------------------------------------------------------------------------------------------------------
# Inputs: hook, dial pulse, dial off-normal, spare button. 10k pull-up, 1k series, 10nF (10 us) at the GPIO.
part("J6", "INPUTS (GH 6-pin)", "Connector_JST:JST_GH_SM06B-GHS-TB_1x06-1MP_P1.25mm_Horizontal",
     {"1": "IN_HOOK", "2": "IN_PULSE", "3": "IN_DIALON", "4": "IN_BUTTON", "5": "GND", "6": "GND", "MP": "GND"},
     lcsc="C133065")
for i, (src, gpio) in enumerate((("IN_HOOK", "HOOK"), ("IN_PULSE", "DIAL_PULSE"), ("IN_DIALON", "DIAL_ON"),
                                 ("IN_BUTTON", "BUTTON"))):
    R(f"R{30 + 3 * i}", "10k", "V3V3", src)
    R(f"R{31 + 3 * i}", "1k", src, gpio)
    Cap(f"C{30 + i}", "10nF", gpio, "GND")

# Mounting holes (M2, plated, to GND)
for h in ("H1", "H2"):
    part(h, "M2", "MountingHole:MountingHole_2.2mm_M2_Pad", {"1": "GND"})

# ---------------------------------------------------------------------------------------------------------
# LCSC numbers for the passives and the parts chosen at BOM time, checked on jlcpcb.com/partdetail 15 Nov 2026.
# B = JLCPCB Basic; P = Promotional Extended (no loading fee for Economic assembly); E = Extended (setup fee).
# (value, footprint) -> number. Values are as written above; voltage ratings shown are the part's, >= what's needed.
LCSC = {
    ("0", R0402): "C17168",        # B UNI-ROYAL 0402WGF0000TCE
    ("33", R0402): "C25105",       # B 0402WGF330JTCE
    ("100", R0402): "C25076",      # B 0402WGF1000TCE
    ("1k", R0402): "C11702",       # B 0402WGF1001TCE
    ("2.2k", R0402): "C25879",     # B 0402WGF2201TCE
    ("5.1k", R0402): "C25905",     # B 0402WGF5101TCE
    ("10k", R0402): "C25744",      # B 0402WGF1002TCE
    ("11k", R0402): "C25749",      # E 0402WGF1102TCE
    ("47k", R0402): "C25792",      # B 0402WGF4702TCE
    ("82k", R0402): "C4142",       # E 0402WGF8202TCE
    ("100k", R0402): "C25741",     # B 0402WGF1003TCE
    ("150k", R0402): "C25755",     # P 0402WGF1503TCE
    ("220", "Resistor_SMD:R_0603_1608Metric"): "C22962",   # B 0603WAF2200T5E
    ("330", "Resistor_SMD:R_0603_1608Metric"): "C23138",   # B 0603WAF3300T5E
    ("47pF C0G", C0402): "C1567",  # B FH 0402CG470J500NT, 50 V C0G
    ("100pF C0G", C0402): "C1546",  # B FH 0402CG101J500NT, 50 V C0G
    ("470pF", C0402): "C1537",     # P FH 0402B471K500NT, 50 V X7R
    ("1nF", C0402): "C1523",       # B FH 0402B102K500NT, 50 V X7R
    ("10nF", C0402): "C15195",     # B Samsung CL05B103KB5NNNC, 50 V X7R
    ("10nF 25V", C0402): "C15195",
    ("100nF", C0402): "C1525",     # B Samsung CL05B104KO5NNNC, 16 V X7R
    ("470nF", C0402): "C47339",    # P Samsung CL05A474KP5NNNC, 10 V X5R
    ("1uF", C0402): "C52923",      # B Samsung CL05A105KA5NQNC, 25 V X5R
    ("2.2uF", C0603): "C23630",    # B Samsung CL10A225KO8NNNC, 16 V X5R
    ("10uF 10V", C0603): "C19702",  # B Samsung CL10A106KP8NNNC, 10 V X5R
    ("22uF 6.3V", C0603): "C59461",  # B Samsung CL10A226MQ8NRNC, 6.3 V X5R
    ("22uF 10V", C0805): "C45783",  # B Samsung CL21A226MAQNNNE, 25 V X5R
    ("10uF 25V", C0805): "C15850",  # B Samsung CL21A106KAYNNNE, 25 V X5R
    ("22uF 25V", C1206): "C12891",  # B Samsung CL31A226KAHNNNE, 25 V X5R
    ("600R@100MHz", FB0603): "C1002",  # B Sunlord GZ1608D601TF, 200 mA
}
CHOSEN = {  # ref -> (number, part), E unless noted
    "C1": ("C232382", "KEMET T520D477M006ATE030 polymer tantalum, 30 mOhm, 7343-31 (3.1 mm tall)"),
    "D2": ("C918844", "Prisemi PTVSHC3D5VU, 5 V unidirectional TVS, SOD-323"),
    "L1": ("C83442", "Sunlord SWPA4018S100MT, 10 uH, 4x4x1.8 mm, 1.6 A"),
    "SW1": ("C269272", "C&K KMR221NGLFS, 4.2x2.8 mm"),
    "SW2": ("C269272", "C&K KMR221NGLFS, 4.2x2.8 mm"),
}
for c in C:
    if not c["lcsc"]:
        c["lcsc"] = LCSC.get((c["value"], c["footprint"]), "") or CHOSEN.get(c["ref"], ("",))[0]


# ---------------------------------------------------------------------------------------------------------
def check():
    nets, seen = {}, {}
    for c in C:
        for pad, n in c["pins"].items():
            key = (c["ref"], pad)
            assert key not in seen, f"{key} on two nets"
            seen[key] = n
            nets.setdefault(n, []).append(f"{c['ref']}.{pad}")
    single = {n: p for n, p in nets.items() if len(p) < 2 and not n.startswith(("SPARE", "TXD", "RXD"))}
    refs = [c["ref"] for c in C]
    assert len(refs) == len(set(refs)), "duplicate refs"
    return nets, single


if __name__ == "__main__":
    nets, single = check()
    print(f"{len(C)} components, {len(nets)} nets")
    print("nets with one pin:", single or "none")
    for k, v in sorted(nets.items()):
        if k not in ("GND", "GND", "V3V3", "V5", "VMIC"):
            continue
        print(f"{k}: {len(v)} pins")
