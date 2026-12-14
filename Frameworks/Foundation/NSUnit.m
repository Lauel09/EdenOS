/* SPDX-License-Identifier: MPL-2.0 */
/* Units, dimensions, converters and measurements.
   Symbols, conversion factors, base units and keyed-archive keys are host facts
   pinned by tools/tests/F37-probe/units.host.txt (macOS 26 arm64). */

#import <Foundation/NSUnit.h>
#import <Foundation/NSMeasurement.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSEnumerator.h>
#import <Foundation/NSException.h>
#import <Foundation/NSKeyedArchiver.h>
#import <Foundation/NSKeyedUnarchiver.h>
#import <Foundation/NSString.h>
#import <objc/runtime.h>
#import <string.h>

/* Class properties are installed from f37UnitDefs in +load, so clang cannot see them. */
#pragma clang diagnostic ignored "-Wobjc-property-implementation"

typedef struct {
    const char *cls;
    const char *prop;
    const char *sym;
    double coef;
    double constant;
    int specifier;
    int inverse;
} F37UnitDef;

static const F37UnitDef f37UnitDefs[] = {
    {"NSUnitAcceleration", "gravity", "g", 9.8100000000000005, 0, 1, 0},
    {"NSUnitAcceleration", "metersPerSecondSquared", "m/s²", 1, 0, 1, 0},
    {"NSUnitAngle", "arcMinutes", "ʹ", 0.016667000000000001, 0, 256, 0},
    {"NSUnitAngle", "arcSeconds", "ʺ", 0.00027777999999999999, 0, 256, 0},
    {"NSUnitAngle", "degrees", "°", 1, 0, 256, 0},
    {"NSUnitAngle", "gradians", "grad", 0.90000000000000002, 0, 256, 0},
    {"NSUnitAngle", "radians", "rad", 57.295779513082323, 0, 256, 0},
    {"NSUnitAngle", "revolutions", "rev", 360, 0, 256, 0},
    {"NSUnitArea", "acres", "ac", 4046.8564224000002, 0, 512, 0},
    {"NSUnitArea", "ares", "a", 100, 0, 512, 0},
    {"NSUnitArea", "hectares", "ha", 10000, 0, 512, 0},
    {"NSUnitArea", "squareCentimeters", "cm²", 0.0001, 0, 512, 0},
    {"NSUnitArea", "squareFeet", "ft²", 0.092903040000000006, 0, 512, 0},
    {"NSUnitArea", "squareInches", "in²", 0.00064515999999999998, 0, 512, 0},
    {"NSUnitArea", "squareKilometers", "km²", 1000000, 0, 512, 0},
    {"NSUnitArea", "squareMegameters", "Mm²", 1000000000000, 0, 512, 0},
    {"NSUnitArea", "squareMeters", "m²", 1, 0, 512, 0},
    {"NSUnitArea", "squareMicrometers", "µm²", 9.9999999999999998e-13, 0, 512, 0},
    {"NSUnitArea", "squareMiles", "mi²", 2589988.1103360001, 0, 512, 0},
    {"NSUnitArea", "squareMillimeters", "mm²", 9.9999999999999995e-07, 0, 512, 0},
    {"NSUnitArea", "squareNanometers", "nm²", 1.0000000000000001e-18, 0, 512, 0},
    {"NSUnitArea", "squareYards", "yd²", 0.83612735999999999, 0, 512, 0},
    {"NSUnitConcentrationMass", "gramsPerLiter", "g/L", 1, 0, -1, 0},
    {"NSUnitConcentrationMass", "milligramsPerDeciliter", "mg/dL", 0.01, 0, -1, 0},
    {"NSUnitDispersion", "partsPerMillion", "ppm", 1, 0, 4611, 0},
    {"NSUnitDuration", "hours", "hr", 3600, 0, 1030, 0},
    {"NSUnitDuration", "microseconds", "µs", 9.9999999999999995e-07, 0, 1030, 0},
    {"NSUnitDuration", "milliseconds", "ms", 0.001, 0, 1030, 0},
    {"NSUnitDuration", "minutes", "min", 60, 0, 1030, 0},
    {"NSUnitDuration", "nanoseconds", "ns", 1.0000000000000001e-09, 0, 1030, 0},
    {"NSUnitDuration", "picoseconds", "ps", 9.9999999999999998e-13, 0, 1030, 0},
    {"NSUnitDuration", "seconds", "s", 1, 0, 1030, 0},
    {"NSUnitElectricCharge", "ampereHours", "Ah", 3600, 0, -1, 0},
    {"NSUnitElectricCharge", "coulombs", "C", 1, 0, -1, 0},
    {"NSUnitElectricCharge", "kiloampereHours", "kAh", 3600000, 0, -1, 0},
    {"NSUnitElectricCharge", "megaampereHours", "MAh", 3600000000, 0, -1, 0},
    {"NSUnitElectricCharge", "microampereHours", "µAh", 0.0035999999999999999, 0, -1, 0},
    {"NSUnitElectricCharge", "milliampereHours", "mAh", 3.6000000000000001, 0, -1, 0},
    {"NSUnitElectricCurrent", "amperes", "A", 1, 0, 3840, 0},
    {"NSUnitElectricCurrent", "kiloamperes", "kA", 1000, 0, 3840, 0},
    {"NSUnitElectricCurrent", "megaamperes", "MA", 1000000, 0, 3840, 0},
    {"NSUnitElectricCurrent", "microamperes", "µA", 9.9999999999999995e-07, 0, 3840, 0},
    {"NSUnitElectricCurrent", "milliamperes", "mA", 0.001, 0, 3840, 0},
    {"NSUnitElectricPotentialDifference", "kilovolts", "kV", 1000, 0, 3843, 0},
    {"NSUnitElectricPotentialDifference", "megavolts", "MV", 1000000, 0, 3843, 0},
    {"NSUnitElectricPotentialDifference", "microvolts", "µV", 9.9999999999999995e-07, 0, 3843, 0},
    {"NSUnitElectricPotentialDifference", "millivolts", "mV", 0.001, 0, 3843, 0},
    {"NSUnitElectricPotentialDifference", "volts", "V", 1, 0, 3843, 0},
    {"NSUnitElectricResistance", "kiloohms", "kΩ", 1000, 0, 3842, 0},
    {"NSUnitElectricResistance", "megaohms", "MΩ", 1000000, 0, 3842, 0},
    {"NSUnitElectricResistance", "microohms", "µΩ", 9.9999999999999995e-07, 0, 3842, 0},
    {"NSUnitElectricResistance", "milliohms", "mΩ", 0.001, 0, 3842, 0},
    {"NSUnitElectricResistance", "ohms", "Ω", 1, 0, 3842, 0},
    {"NSUnitEnergy", "calories", "cal", 4.1840000000000002, 0, 3074, 0},
    {"NSUnitEnergy", "foodcalories", "C", 4184, 0, 3074, 0},
    {"NSUnitEnergy", "joules", "J", 1, 0, 3074, 0},
    {"NSUnitEnergy", "kilocalories", "kCal", 4184, 0, 3074, 0},
    {"NSUnitEnergy", "kilojoules", "kJ", 1000, 0, 3074, 0},
    {"NSUnitEnergy", "kilowattHours", "kWh", 3600000, 0, 3074, 0},
    {"NSUnitFrequency", "framesPerSecond", "fps", 1, 0, 4096, 0},
    {"NSUnitFrequency", "gigahertz", "GHz", 1000000000, 0, 4096, 0},
    {"NSUnitFrequency", "hertz", "Hz", 1, 0, 4096, 0},
    {"NSUnitFrequency", "kilohertz", "kHz", 1000, 0, 4096, 0},
    {"NSUnitFrequency", "megahertz", "MHz", 1000000, 0, 4096, 0},
    {"NSUnitFrequency", "microhertz", "µHz", 9.9999999999999995e-07, 0, 4096, 0},
    {"NSUnitFrequency", "millihertz", "mHz", 0.001, 0, 4096, 0},
    {"NSUnitFrequency", "nanohertz", "nHz", 1.0000000000000001e-09, 0, 4096, 0},
    {"NSUnitFrequency", "terahertz", "THz", 1000000000000, 0, 4096, 0},
    {"NSUnitFuelEfficiency", "litersPer100Kilometers", "L/100km", 1, 0, 3330, 0},
    {"NSUnitFuelEfficiency", "milesPerGallon", "mpg", 235.215, 0, 3330, 1},
    {"NSUnitFuelEfficiency", "milesPerImperialGallon", "mpg", 282.48099999999999, 0, 3330, 1},
    {"NSUnitIlluminance", "lux", "lx", 1, 0, 4352, 0},
    {"NSUnitLength", "astronomicalUnits", "ua", 149597870700, 0, 1280, 0},
    {"NSUnitLength", "centimeters", "cm", 0.01, 0, 1280, 0},
    {"NSUnitLength", "decameters", "dam", 10, 0, 1280, 0},
    {"NSUnitLength", "decimeters", "dm", 0.10000000000000001, 0, 1280, 0},
    {"NSUnitLength", "fathoms", "ftm", 1.8288, 0, 1280, 0},
    {"NSUnitLength", "feet", "ft", 0.30480000000000002, 0, 1280, 0},
    {"NSUnitLength", "furlongs", "fur", 201.16800000000001, 0, 1280, 0},
    {"NSUnitLength", "hectometers", "hm", 100, 0, 1280, 0},
    {"NSUnitLength", "inches", "in", 0.025399999999999999, 0, 1280, 0},
    {"NSUnitLength", "kilometers", "km", 1000, 0, 1280, 0},
    {"NSUnitLength", "lightyears", "ly", 9460730472580800, 0, 1280, 0},
    {"NSUnitLength", "megameters", "Mm", 1000000, 0, 1280, 0},
    {"NSUnitLength", "meters", "m", 1, 0, 1280, 0},
    {"NSUnitLength", "micrometers", "µm", 9.9999999999999995e-07, 0, 1280, 0},
    {"NSUnitLength", "miles", "mi", 1609.3440000000001, 0, 1280, 0},
    {"NSUnitLength", "millimeters", "mm", 0.001, 0, 1280, 0},
    {"NSUnitLength", "nanometers", "nm", 1.0000000000000001e-09, 0, 1280, 0},
    {"NSUnitLength", "nauticalMiles", "NM", 1852, 0, 1280, 0},
    {"NSUnitLength", "parsecs", "pc", 30856775814913672, 0, 1280, 0},
    {"NSUnitLength", "picometers", "pm", 9.9999999999999998e-13, 0, 1280, 0},
    {"NSUnitLength", "scandinavianMiles", "smi", 10000, 0, 1280, 0},
    {"NSUnitLength", "yards", "yd", 0.91439999999999999, 0, 1280, 0},
    {"NSUnitMass", "carats", "ct", 0.00020000000000000001, 0, 1537, 0},
    {"NSUnitMass", "centigrams", "cg", 1.0000000000000001e-05, 0, 1537, 0},
    {"NSUnitMass", "decigrams", "dg", 0.0001, 0, 1537, 0},
    {"NSUnitMass", "grams", "g", 0.001, 0, 1537, 0},
    {"NSUnitMass", "kilograms", "kg", 1, 0, 1537, 0},
    {"NSUnitMass", "metricTons", "t", 1000, 0, 1537, 0},
    {"NSUnitMass", "micrograms", "µg", 1.0000000000000001e-09, 0, 1537, 0},
    {"NSUnitMass", "milligrams", "mg", 9.9999999999999995e-07, 0, 1537, 0},
    {"NSUnitMass", "nanograms", "ng", 9.9999999999999998e-13, 0, 1537, 0},
    {"NSUnitMass", "ounces", "oz", 0.0283495, 0, 1537, 0},
    {"NSUnitMass", "ouncesTroy", "oz t", 0.031103479999999999, 0, 1537, 0},
    {"NSUnitMass", "picograms", "pg", 1.0000000000000001e-15, 0, 1537, 0},
    {"NSUnitMass", "poundsMass", "lb", 0.453592, 0, 1537, 0},
    {"NSUnitMass", "shortTons", "ton", 907.18499999999995, 0, 1537, 0},
    {"NSUnitMass", "slugs", "slug", 14.5939, 0, 1537, 0},
    {"NSUnitMass", "stones", "st", 6.3502900000000002, 0, 1537, 0},
    {"NSUnitPower", "femtowatts", "fW", 1.0000000000000001e-15, 0, 1792, 0},
    {"NSUnitPower", "gigawatts", "GW", 1000000000, 0, 1792, 0},
    {"NSUnitPower", "horsepower", "hp", 745.70000000000005, 0, 1792, 0},
    {"NSUnitPower", "kilowatts", "kW", 1000, 0, 1792, 0},
    {"NSUnitPower", "megawatts", "MW", 1000000, 0, 1792, 0},
    {"NSUnitPower", "microwatts", "µW", 9.9999999999999995e-07, 0, 1792, 0},
    {"NSUnitPower", "milliwatts", "mW", 0.001, 0, 1792, 0},
    {"NSUnitPower", "nanowatts", "nW", 1.0000000000000001e-09, 0, 1792, 0},
    {"NSUnitPower", "picowatts", "pW", 9.9999999999999998e-13, 0, 1792, 0},
    {"NSUnitPower", "terawatts", "TW", 1000000000000, 0, 1792, 0},
    {"NSUnitPower", "watts", "W", 1, 0, 1792, 0},
    {"NSUnitPressure", "bars", "bar", 100000, 0, -1, 0},
    {"NSUnitPressure", "gigapascals", "GPa", 1000000000, 0, -1, 0},
    {"NSUnitPressure", "hectopascals", "hPa", 100, 0, -1, 0},
    {"NSUnitPressure", "inchesOfMercury", "inHg", 3386.3899999999999, 0, -1, 0},
    {"NSUnitPressure", "kilopascals", "kPa", 1000, 0, -1, 0},
    {"NSUnitPressure", "megapascals", "MPa", 1000000, 0, -1, 0},
    {"NSUnitPressure", "millibars", "mbar", 100, 0, -1, 0},
    {"NSUnitPressure", "millimetersOfMercury", "mmHg", 133.322, 0, -1, 0},
    {"NSUnitPressure", "newtonsPerMetersSquared", "N/m²", 1, 0, -1, 0},
    {"NSUnitPressure", "poundsForcePerSquareInch", "psi", 6894.7600000000002, 0, -1, 0},
    {"NSUnitSpeed", "kilometersPerHour", "km/h", 0.27777800000000002, 0, 2304, 0},
    {"NSUnitSpeed", "knots", "kn", 0.51444400000000001, 0, 2304, 0},
    {"NSUnitSpeed", "metersPerSecond", "m/s", 1, 0, 2304, 0},
    {"NSUnitSpeed", "milesPerHour", "mph", 0.44703999999999999, 0, 2304, 0},
    {"NSUnitTemperature", "celsius", "°C", 1, 273.14999999999998, 2562, 0},
    {"NSUnitTemperature", "fahrenheit", "°F", 0.55555555555556002, 255.37222222222428, 2562, 0},
    {"NSUnitTemperature", "kelvin", "K", 1, 0, 2562, 0},
    {"NSUnitVolume", "acreFeet", "af", 1233000, 0, 2816, 0},
    {"NSUnitVolume", "bushels", "bsh", 35.239100000000001, 0, 2816, 0},
    {"NSUnitVolume", "centiliters", "cL", 0.01, 0, 2816, 0},
    {"NSUnitVolume", "cubicCentimeters", "cm³", 0.001, 0, 2816, 0},
    {"NSUnitVolume", "cubicDecimeters", "dm³", 1, 0, 2816, 0},
    {"NSUnitVolume", "cubicFeet", "ft³", 28.316800000000001, 0, 2816, 0},
    {"NSUnitVolume", "cubicInches", "in³", 0.016387100000000002, 0, 2816, 0},
    {"NSUnitVolume", "cubicKilometers", "km³", 1000000000000, 0, 2816, 0},
    {"NSUnitVolume", "cubicMeters", "m³", 1000, 0, 2816, 0},
    {"NSUnitVolume", "cubicMiles", "mi³", 4168000000000, 0, 2816, 0},
    {"NSUnitVolume", "cubicMillimeters", "mm³", 9.9999999999999995e-07, 0, 2816, 0},
    {"NSUnitVolume", "cubicYards", "yd³", 764.55499999999995, 0, 2816, 0},
    {"NSUnitVolume", "cups", "cup", 0.23999999999999999, 0, 2816, 0},
    {"NSUnitVolume", "deciliters", "dL", 0.10000000000000001, 0, 2816, 0},
    {"NSUnitVolume", "fluidOunces", "fl oz", 0.029573499999999999, 0, 2816, 0},
    {"NSUnitVolume", "gallons", "gal", 3.7854100000000002, 0, 2816, 0},
    {"NSUnitVolume", "imperialFluidOunces", "fl oz", 0.0284131, 0, 2816, 0},
    {"NSUnitVolume", "imperialGallons", "gal", 4.5460900000000004, 0, 2816, 0},
    {"NSUnitVolume", "imperialPints", "pt", 0.56826100000000002, 0, 2816, 0},
    {"NSUnitVolume", "imperialQuarts", "qt", 1.13652, 0, 2816, 0},
    {"NSUnitVolume", "imperialTablespoons", "tbsp", 0.017758199999999998, 0, 2816, 0},
    {"NSUnitVolume", "imperialTeaspoons", "tsp", 0.0059193900000000001, 0, 2816, 0},
    {"NSUnitVolume", "kiloliters", "kL", 1000, 0, 2816, 0},
    {"NSUnitVolume", "liters", "L", 1, 0, 2816, 0},
    {"NSUnitVolume", "megaliters", "ML", 1000000, 0, 2816, 0},
    {"NSUnitVolume", "metricCups", "metric cup", 0.25, 0, 2816, 0},
    {"NSUnitVolume", "milliliters", "mL", 0.001, 0, 2816, 0},
    {"NSUnitVolume", "pints", "pt", 0.47317599999999999, 0, 2816, 0},
    {"NSUnitVolume", "quarts", "qt", 0.946353, 0, 2816, 0},
    {"NSUnitVolume", "tablespoons", "tbsp", 0.014786799999999999, 0, 2816, 0},
    {"NSUnitVolume", "teaspoons", "tsp", 0.0049289199999999998, 0, 2816, 0},
    {"NSUnitInformationStorage", "bits", "bit", 0.125, 0, 3585, 0},
    {"NSUnitInformationStorage", "bytes", "B", 1, 0, 3585, 0},
    {"NSUnitInformationStorage", "exabits", "Eb", 1.25e+17, 0, 3585, 0},
    {"NSUnitInformationStorage", "exabytes", "EB", 1e+18, 0, 3585, 0},
    {"NSUnitInformationStorage", "exbibits", "Eib", 1.4411518807585587e+17, 0, 3585, 0},
    {"NSUnitInformationStorage", "exbibytes", "EiB", 1.152921504606847e+18, 0, 3585, 0},
    {"NSUnitInformationStorage", "gibibits", "Gib", 134217728, 0, 3585, 0},
    {"NSUnitInformationStorage", "gibibytes", "GiB", 1073741824, 0, 3585, 0},
    {"NSUnitInformationStorage", "gigabits", "Gb", 125000000, 0, 3585, 0},
    {"NSUnitInformationStorage", "gigabytes", "GB", 1000000000, 0, 3585, 0},
    {"NSUnitInformationStorage", "kibibits", "Kib", 128, 0, 3585, 0},
    {"NSUnitInformationStorage", "kibibytes", "KiB", 1024, 0, 3585, 0},
    {"NSUnitInformationStorage", "kilobits", "kb", 125, 0, 3585, 0},
    {"NSUnitInformationStorage", "kilobytes", "kB", 1000, 0, 3585, 0},
    {"NSUnitInformationStorage", "mebibits", "Mib", 131072, 0, 3585, 0},
    {"NSUnitInformationStorage", "mebibytes", "MiB", 1048576, 0, 3585, 0},
    {"NSUnitInformationStorage", "megabits", "Mb", 125000, 0, 3585, 0},
    {"NSUnitInformationStorage", "megabytes", "MB", 1000000, 0, 3585, 0},
    {"NSUnitInformationStorage", "nibbles", "nibble", 0.5, 0, 3585, 0},
    {"NSUnitInformationStorage", "pebibits", "Pib", 140737488355328, 0, 3585, 0},
    {"NSUnitInformationStorage", "pebibytes", "PiB", 1125899906842624, 0, 3585, 0},
    {"NSUnitInformationStorage", "petabits", "Pb", 125000000000000, 0, 3585, 0},
    {"NSUnitInformationStorage", "petabytes", "PB", 1000000000000000, 0, 3585, 0},
    {"NSUnitInformationStorage", "tebibits", "Tib", 137438953472, 0, 3585, 0},
    {"NSUnitInformationStorage", "tebibytes", "TiB", 1099511627776, 0, 3585, 0},
    {"NSUnitInformationStorage", "terabits", "Tb", 125000000000, 0, 3585, 0},
    {"NSUnitInformationStorage", "terabytes", "TB", 1000000000000, 0, 3585, 0},
    {"NSUnitInformationStorage", "yobibits", "Yib", 1.5111572745182865e+23, 0, 3585, 0},
    {"NSUnitInformationStorage", "yobibytes", "YiB", 1.2089258196146292e+24, 0, 3585, 0},
    {"NSUnitInformationStorage", "yottabits", "Yb", 1.25e+23, 0, 3585, 0},
    {"NSUnitInformationStorage", "yottabytes", "YB", 9.9999999999999998e+23, 0, 3585, 0},
    {"NSUnitInformationStorage", "zebibits", "Zib", 1.4757395258967641e+20, 0, 3585, 0},
    {"NSUnitInformationStorage", "zebibytes", "ZiB", 1.1805916207174113e+21, 0, 3585, 0},
    {"NSUnitInformationStorage", "zettabits", "Zb", 1.25e+20, 0, 3585, 0},
    {"NSUnitInformationStorage", "zettabytes", "ZB", 1e+21, 0, 3585, 0},
};

static const struct { const char *cls; const char *base; } f37BaseUnits[] = {
    {"NSUnitAcceleration", "metersPerSecondSquared"},
    {"NSUnitAngle", "degrees"},
    {"NSUnitArea", "squareMeters"},
    {"NSUnitConcentrationMass", "gramsPerLiter"},
    {"NSUnitDispersion", "partsPerMillion"},
    {"NSUnitDuration", "seconds"},
    {"NSUnitElectricCharge", "coulombs"},
    {"NSUnitElectricCurrent", "amperes"},
    {"NSUnitElectricPotentialDifference", "volts"},
    {"NSUnitElectricResistance", "ohms"},
    {"NSUnitEnergy", "joules"},
    {"NSUnitFrequency", "hertz"},
    {"NSUnitFuelEfficiency", "litersPer100Kilometers"},
    {"NSUnitIlluminance", "lux"},
    {"NSUnitLength", "meters"},
    {"NSUnitMass", "kilograms"},
    {"NSUnitPower", "watts"},
    {"NSUnitPressure", "newtonsPerMetersSquared"},
    {"NSUnitSpeed", "metersPerSecond"},
    {"NSUnitTemperature", "kelvin"},
    {"NSUnitVolume", "liters"},
    {"NSUnitInformationStorage", "bytes"},
};

static NSMutableDictionary *f37UnitCache = nil;

static const F37UnitDef *F37FindDef(const char *cls, const char *prop) {
    for (unsigned i = 0; i < sizeof(f37UnitDefs) / sizeof(f37UnitDefs[0]); i++) {
        if (strcmp(f37UnitDefs[i].cls, cls) == 0 && strcmp(f37UnitDefs[i].prop, prop) == 0)
            return &f37UnitDefs[i];
    }
    return NULL;
}

static int F37SpecifierForClass(const char *cls) {
    for (unsigned i = 0; i < sizeof(f37UnitDefs) / sizeof(f37UnitDefs[0]); i++) {
        if (strcmp(f37UnitDefs[i].cls, cls) == 0)
            return f37UnitDefs[i].specifier;
    }
    return -1;
}

@interface F37InverseUnitConverter : NSUnitConverter {
    double _factor;
}
- (instancetype)initWithFactor:(double)factor;
- (double)factor;
@end

static id F37UnitGetter(Class self, SEL _cmd) {
    const char *cname = class_getName(self);
    const char *pname = sel_getName(_cmd);
    const F37UnitDef *def = F37FindDef(cname, pname);
    if (def == NULL)
        return nil;
    if (f37UnitCache == nil)
        f37UnitCache = [[NSMutableDictionary alloc] init];
    NSString *key = [NSString stringWithFormat:@"%s.%s", cname, pname];
    id cached = [f37UnitCache objectForKey:key];
    if (cached != nil)
        return cached;
    Class cls = NSClassFromString([NSString stringWithUTF8String:cname]);
    NSString *symbol = [NSString stringWithUTF8String:def->sym];
    NSUnit *unit;
    if (def->inverse)
        unit = [[cls alloc] initWithSymbol:symbol
                                 converter:[[[F37InverseUnitConverter alloc] initWithFactor:def->coef] autorelease]];
    else
        unit = [[cls alloc] initWithSymbol:symbol
                                 converter:[[[NSUnitConverterLinear alloc] initWithCoefficient:def->coef
                                                                                       constant:def->constant] autorelease]];
    [f37UnitCache setObject:unit forKey:key];
    [unit release];
    return unit;
}

@implementation NSUnitConverter

- (double)baseUnitValueFromValue:(double)value {
    [self doesNotRecognizeSelector:_cmd];
    return 0;
}

- (double)valueFromBaseUnitValue:(double)baseUnitValue {
    [self doesNotRecognizeSelector:_cmd];
    return 0;
}

+ (BOOL)supportsSecureCoding {
    return YES;
}

@end

@implementation NSUnitConverterLinear {
    double _coefficient;
    double _constant;
}

- (instancetype)initWithCoefficient:(double)coefficient {
    return [self initWithCoefficient:coefficient constant:0];
}

- (instancetype)initWithCoefficient:(double)coefficient constant:(double)constant {
    self = [super init];
    if (self != nil) {
        _coefficient = coefficient;
        _constant = constant;
    }
    return self;
}

- (double)coefficient {
    return _coefficient;
}

- (double)constant {
    return _constant;
}

- (double)baseUnitValueFromValue:(double)value {
    return value * _coefficient + _constant;
}

- (double)valueFromBaseUnitValue:(double)baseUnitValue {
    return (baseUnitValue - _constant) / _coefficient;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeDouble:_coefficient forKey:@"NS.coefficient"];
    [coder encodeDouble:_constant forKey:@"NS.constant"];
}

- (id)initWithCoder:(NSCoder *)coder {
    self = [super init];
    if (self != nil) {
        _coefficient = [coder decodeDoubleForKey:@"NS.coefficient"];
        _constant = [coder decodeDoubleForKey:@"NS.constant"];
    }
    return self;
}

- (id)copyWithZone:(NSZone *)zone {
    return [self retain];
}

- (NSString *)description {
    return [NSString stringWithFormat:@"<%@: %p> coefficient: %g constant: %g",
            [self class], self, _coefficient, _constant];
}

@end

@implementation F37InverseUnitConverter

- (instancetype)initWithFactor:(double)factor {
    self = [super init];
    if (self != nil)
        _factor = factor;
    return self;
}

- (double)factor {
    return _factor;
}

- (double)baseUnitValueFromValue:(double)value {
    return _factor / value;
}

- (double)valueFromBaseUnitValue:(double)baseUnitValue {
    return _factor / baseUnitValue;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeDouble:_factor forKey:@"F37.factor"];
}

- (id)initWithCoder:(NSCoder *)coder {
    self = [super init];
    if (self != nil)
        _factor = [coder decodeDoubleForKey:@"F37.factor"];
    return self;
}

@end

@implementation NSUnit {
    NSString *_symbol;
}

+ (void)load {
    for (unsigned i = 0; i < sizeof(f37UnitDefs) / sizeof(f37UnitDefs[0]); i++) {
        Class cls = NSClassFromString([NSString stringWithUTF8String:f37UnitDefs[i].cls]);
        if (cls == Nil)
            continue;
        class_addMethod(object_getClass(cls), sel_registerName(f37UnitDefs[i].prop),
                        (IMP)F37UnitGetter, "@@:");
    }
}

- (instancetype)initWithSymbol:(NSString *)symbol {
    self = [super init];
    if (self != nil)
        _symbol = [symbol copy];
    return self;
}

- (NSString *)symbol {
    return _symbol;
}

- (void)dealloc {
    [_symbol release];
    [super dealloc];
}

- (id)copyWithZone:(NSZone *)zone {
    return [self retain];
}

- (NSString *)description {
    return [NSString stringWithFormat:@"<%@: %p> %@", [self class], self, _symbol];
}

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeObject:_symbol forKey:@"NS.symbol"];
}

- (id)initWithCoder:(NSCoder *)coder {
    self = [super init];
    if (self != nil)
        _symbol = [[coder decodeObjectForKey:@"NS.symbol"] copy];
    return self;
}

@end

@implementation NSDimension {
    NSUnitConverter *_converter;
}

+ (instancetype)baseUnit {
    const char *cname = class_getName(self);
    for (unsigned i = 0; i < sizeof(f37BaseUnits) / sizeof(f37BaseUnits[0]); i++) {
        if (strcmp(f37BaseUnits[i].cls, cname) == 0)
            return F37UnitGetter(self, sel_registerName(f37BaseUnits[i].base));
    }
    return nil;
}

- (instancetype)initWithSymbol:(NSString *)symbol converter:(NSUnitConverter *)converter {
    self = [super initWithSymbol:symbol];
    if (self != nil)
        _converter = [converter retain];
    return self;
}

- (NSUnitConverter *)converter {
    return _converter;
}

- (void)dealloc {
    [_converter release];
    [super dealloc];
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [super encodeWithCoder:coder];
    [coder encodeObject:_converter forKey:@"NS.converter"];
    int specifier = F37SpecifierForClass(class_getName([self class]));
    if (specifier >= 0)
        [coder encodeInt:specifier forKey:@"NS.specifier"];
}

- (id)initWithCoder:(NSCoder *)coder {
    self = [super initWithCoder:coder];
    if (self != nil)
        _converter = [[coder decodeObjectForKey:@"NS.converter"] retain];
    return self;
}

@end

@implementation NSUnitAcceleration
+ (instancetype)baseUnit { return [self metersPerSecondSquared]; }
@end
@implementation NSUnitAngle
+ (instancetype)baseUnit { return [self degrees]; }
@end
@implementation NSUnitArea
+ (instancetype)baseUnit { return [self squareMeters]; }
@end
@implementation NSUnitConcentrationMass
+ (instancetype)baseUnit { return [self gramsPerLiter]; }
+ (NSUnitConcentrationMass *)millimolesPerLiterWithGramsPerMole:(double)gramsPerMole {
    return [[[self alloc] initWithSymbol:@"mmol/L"
                               converter:[[[NSUnitConverterLinear alloc] initWithCoefficient:gramsPerMole / 1000.0
                                                                                    constant:0] autorelease]] autorelease];
}
@end
@implementation NSUnitDispersion
+ (instancetype)baseUnit { return [self partsPerMillion]; }
@end
@implementation NSUnitDuration
+ (instancetype)baseUnit { return [self seconds]; }
@end
@implementation NSUnitElectricCharge
+ (instancetype)baseUnit { return [self coulombs]; }
@end
@implementation NSUnitElectricCurrent
+ (instancetype)baseUnit { return [self amperes]; }
@end
@implementation NSUnitElectricPotentialDifference
+ (instancetype)baseUnit { return [self volts]; }
@end
@implementation NSUnitElectricResistance
+ (instancetype)baseUnit { return [self ohms]; }
@end
@implementation NSUnitEnergy
+ (instancetype)baseUnit { return [self joules]; }
@end
@implementation NSUnitFrequency
+ (instancetype)baseUnit { return [self hertz]; }
@end
@implementation NSUnitFuelEfficiency
+ (instancetype)baseUnit { return [self litersPer100Kilometers]; }
@end
@implementation NSUnitIlluminance
+ (instancetype)baseUnit { return [self lux]; }
@end
@implementation NSUnitLength
+ (instancetype)baseUnit { return [self meters]; }
@end
@implementation NSUnitMass
+ (instancetype)baseUnit { return [self kilograms]; }
@end
@implementation NSUnitPower
+ (instancetype)baseUnit { return [self watts]; }
@end
@implementation NSUnitPressure
+ (instancetype)baseUnit { return [self newtonsPerMetersSquared]; }
@end
@implementation NSUnitSpeed
+ (instancetype)baseUnit { return [self metersPerSecond]; }
@end
@implementation NSUnitTemperature
+ (instancetype)baseUnit { return [self kelvin]; }
@end
@implementation NSUnitVolume
+ (instancetype)baseUnit { return [self liters]; }
@end
@implementation NSUnitInformationStorage
+ (instancetype)baseUnit { return [self bytes]; }
@end

@implementation NSMeasurement {
    NSUnit *_unit;
    double _doubleValue;
}

- (instancetype)initWithDoubleValue:(double)doubleValue unit:(NSUnit *)unit {
    if (unit == nil)
        [NSException raise:NSInvalidArgumentException format:@"Must pass in an NSUnit object!"];
    self = [super init];
    if (self != nil) {
        _unit = [unit retain];
        _doubleValue = doubleValue;
    }
    return self;
}

- (NSUnit *)unit {
    return _unit;
}

- (double)doubleValue {
    return _doubleValue;
}

- (void)dealloc {
    [_unit release];
    [super dealloc];
}

- (id)copyWithZone:(NSZone *)zone {
    return [self retain];
}

- (BOOL)canBeConvertedToUnit:(NSUnit *)unit {
    if (![unit isKindOfClass:[NSUnit class]])
        return NO;
    return [unit class] == [_unit class];
}

- (NSMeasurement *)measurementByConvertingToUnit:(NSUnit *)unit {
    if (![self canBeConvertedToUnit:unit])
        [NSException raise:NSInvalidArgumentException
                    format:@"Cannot convert measurements of differing unit types! self: %@ unit: %@",
                           [_unit class], [unit class]];
    NSUnitConverter *from = [(NSDimension *)_unit converter];
    NSUnitConverter *to = [(NSDimension *)unit converter];
    double base = [from baseUnitValueFromValue:_doubleValue];
    return [[[NSMeasurement alloc] initWithDoubleValue:[to valueFromBaseUnitValue:base]
                                                  unit:unit] autorelease];
}

- (NSMeasurement *)measurementByAddingMeasurement:(NSMeasurement *)measurement {
    if (![measurement isKindOfClass:[NSMeasurement class]] ||
        [[measurement unit] class] != [_unit class])
        [NSException raise:NSInvalidArgumentException
                    format:@"Cannot add measurements of differing unit types! lhs: %@ rhs: %@",
                           [_unit class], [[measurement unit] class]];
    NSMeasurement *other = [measurement measurementByConvertingToUnit:_unit];
    return [[[NSMeasurement alloc] initWithDoubleValue:_doubleValue + [other doubleValue]
                                                  unit:_unit] autorelease];
}

- (NSMeasurement *)measurementBySubtractingMeasurement:(NSMeasurement *)measurement {
    if (![measurement isKindOfClass:[NSMeasurement class]] ||
        [[measurement unit] class] != [_unit class])
        [NSException raise:NSInvalidArgumentException
                    format:@"Cannot subtract measurements of differing unit types! lhs: %@ rhs: %@",
                           [_unit class], [[measurement unit] class]];
    NSMeasurement *other = [measurement measurementByConvertingToUnit:_unit];
    return [[[NSMeasurement alloc] initWithDoubleValue:_doubleValue - [other doubleValue]
                                                  unit:_unit] autorelease];
}

- (BOOL)isEqual:(id)object {
    if (self == object)
        return YES;
    if (![object isKindOfClass:[NSMeasurement class]])
        return NO;
    NSMeasurement *other = object;
    return [_unit isEqual:other->_unit] && _doubleValue == other->_doubleValue;
}

- (NSUInteger)hash {
    unsigned long long bits;
    memcpy(&bits, &_doubleValue, sizeof(bits));
    return [_unit hash] ^ (NSUInteger)(bits ^ (bits >> 32));
}

- (NSString *)description {
    return [NSString stringWithFormat:@"<%@: %p> value: %f unit: %@",
            [self class], self, _doubleValue, [_unit symbol]];
}

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeObject:_unit forKey:@"NS.unit"];
    [coder encodeDouble:_doubleValue forKey:@"NS.value"];
}

- (id)initWithCoder:(NSCoder *)coder {
    self = [super init];
    if (self != nil) {
        _unit = [[coder decodeObjectForKey:@"NS.unit"] retain];
        _doubleValue = [coder decodeDoubleForKey:@"NS.value"];
    }
    return self;
}

@end
