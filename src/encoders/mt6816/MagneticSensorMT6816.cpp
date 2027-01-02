
#include "common/foc_utils.h"
#include "common/time_utils.h"
#include "MagneticSensorMT6816.h"


MagneticSensorMT6816::MagneticSensorMT6816(int nCS, SPISettings settings) : MT6816(settings, nCS) {
}

MagneticSensorMT6816::~MagneticSensorMT6816(){
}

void MagneticSensorMT6816::init(SPIClass* _spi) {
    this->MT6816::init(_spi);
    this->Sensor::init();
}

float MagneticSensorMT6816::getSensorAngle() {
    uint16_t raw_angle_data = readRawAngle();

    if (raw_angle_data == MT6816_READ_ERROR || this->MT6816::isNoMagneticReading()) {
        return -1; // return -1 to signal the error, the position is kept
    }

    return static_cast<float>(raw_angle_data) / MT6816_CPR * _2PI;
}