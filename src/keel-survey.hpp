#pragma once
#include <istream>
#include <ostream>

namespace keel_survey {
enum class Stage { Offer, Dive, Return, Calibrated };
class Log {
    Stage stage_{Stage::Offer};
public:
    Stage stage() const {return stage_;}
    bool active() const {return stage_==Stage::Dive||stage_==Stage::Return;}
    bool open(bool recorderFiled){
        if(!recorderFiled||stage_!=Stage::Offer)return false;
        stage_=Stage::Dive;
        return true;
    }
    bool take(){
        if(stage_!=Stage::Dive)return false;
        stage_=Stage::Return;
        return true;
    }
    bool file(){
        if(stage_!=Stage::Return)return false;
        stage_=Stage::Calibrated;
        return true;
    }
    // A no-cost, permanent horizontal trim calibration. Fin installation
    // is separate, so players who took another upgrade still get a benefit.
    static constexpr double Trim=1.10, MaxSwimPower=1.25*Trim;
    double swimPower(double fin,double size) const {
        return size==1. ? fin*(stage_==Stage::Calibrated?Trim:1.) : 1.;
    }
    void write(std::ostream& out) const {
        if(stage_!=Stage::Offer)out<<"keel_survey 1 "<<int(stage_)<<'\n';
    }
    bool read(std::istream& in){
        int schema=0,stage=0;
        if(!(in>>schema>>stage)||schema!=1||stage<0||stage>int(Stage::Calibrated))return false;
        in>>std::ws;
        if(!in.eof()||in.bad())return false;
        stage_=static_cast<Stage>(stage);
        return true;
    }
};
}
