#pragma once

#include <Arduino.h>
#include <Adafruit_NeoPixel.h>

class BleStatusLed
{
public:
    BleStatusLed()
        : pixel_(1, 48, NEO_GRB + NEO_KHZ800),
          connected_(false),
          blinkOn_(false),
          lastBlinkMs_(0),
          presetColorValid_(false),
          presetRed_(0),
          presetGreen_(0),
          presetBlue_(255),
          flashUntilMs_(0)
    {
    }

    void begin()
    {
        pixel_.begin();
        setNominalBrightness();
        pixel_.clear();
        pixel_.show();
        setConnected(false);
    }

    void setConnected(bool connected)
    {
        connected_ = connected;
        if (connected_)
        {
            applyNominalColor();
        }
        else
        {
            blinkOn_ = true;
            lastBlinkMs_ = millis();
            applyNominalColor();
        }
    }

    void setPresetRgb(uint8_t red, uint8_t green, uint8_t blue)
    {
        presetRed_ = red;
        presetGreen_ = green;
        presetBlue_ = blue;
        presetColorValid_ = true;
        if (connected_)
        {
            applyNominalColor();
        }
    }

    void flash()
    {
        pixel_.setBrightness(255);
        if (presetColorValid_)
        {
            pixel_.setPixelColor(0, pixel_.Color(presetRed_, presetGreen_, presetBlue_));
        }
        else
        {
            pixel_.setPixelColor(0, pixel_.Color(0, 0, 255));
        }
        pixel_.show();
        flashUntilMs_ = millis() + 60;
    }

    void update()
    {
        const uint32_t now = millis();
        if (flashUntilMs_ != 0)
        {
            if ((int32_t)(now - flashUntilMs_) >= 0)
            {
                setNominalBrightness();
                flashUntilMs_ = 0;
                applyNominalColor();
            }
            return;
        }

        if (connected_)
        {
            return;
        }

        if ((uint32_t)(now - lastBlinkMs_) >= 500)
        {
            lastBlinkMs_ = now;
            blinkOn_ = !blinkOn_;
            setNominalBrightness();
            pixel_.setPixelColor(0, pixel_.Color(
                0,
                0,
                blinkOn_ ? 255 : 0));
            pixel_.show();
        }
    }

private:
    Adafruit_NeoPixel pixel_;
    bool connected_;
    bool blinkOn_;
    uint32_t lastBlinkMs_;
    bool presetColorValid_;
    uint8_t presetRed_;
    uint8_t presetGreen_;
    uint8_t presetBlue_;
    uint32_t flashUntilMs_;

    void setNominalBrightness()
    {
        pixel_.setBrightness(76);
    }

    void applyNominalColor()
    {
        if (flashUntilMs_ != 0)
        {
            return;
        }
        setNominalBrightness();
        if (connected_ && presetColorValid_)
        {
            pixel_.setPixelColor(0, pixel_.Color(presetRed_, presetGreen_, presetBlue_));
        }
        else
        {
            pixel_.setPixelColor(0, pixel_.Color(0, 0, 255));
        }
        pixel_.show();
    }
};
