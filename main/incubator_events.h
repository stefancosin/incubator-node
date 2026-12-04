#ifndef INCUBATOR_EVENTS_H
#define INCUBATOR_EVENTS_H

enum class IncubatorMode {
    Auto = 0,
    Manual,
};

enum class PeripheralId {
    Heater = 0,
    Cooler,
    Alarm,
    Motor,
    Count,
};

enum class ControlEventType {
    SensorReading,
    ModeSet,
    ActuatorSet,
    TempLowSet,
    TempHighSet,
};

struct ControlEvent {
    ControlEventType type;
    union {
        struct {
            float temperature;
            float humidity;
            bool valid;
        } sensor;
        struct {
            IncubatorMode mode;
        } mode;
        struct {
            PeripheralId peripheral;
            bool on;
        } actuator;
        struct {
            float value;
        } tempThreshold;
    } data;
};

enum class MotorCmdType {
    AutoTurn180,
    ManualOn,
    ManualOff,
};

struct MotorCmd {
    MotorCmdType type;
};

#endif /* INCUBATOR_EVENTS_H */
