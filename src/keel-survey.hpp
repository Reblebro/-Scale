#pragma once
#include <cmath>
#include <istream>
#include <ostream>

namespace keel_survey {
enum class Stage { Offer, Dive, Return, Calibrated };
enum class Direction { None, Dive, Descend, Rise, Look };
inline Direction plateDirection(double horizontal,double eyeFromPlate,bool submerged,bool aligned){
    if(!std::isfinite(horizontal)||!std::isfinite(eyeFromPlate)||horizontal<0.||horizontal>5.||!aligned)
        return Direction::None;
    if(!submerged)return Direction::Dive;
    if(eyeFromPlate>.45)return Direction::Descend;
    if(eyeFromPlate<-.45)return Direction::Rise;
    return Direction::Look;
}
class Log {
    Stage stage_{Stage::Offer};
    bool hidden_{};
public:
    Stage stage() const {return stage_;}
    bool active() const {return stage_==Stage::Dive||stage_==Stage::Return;}
    bool tracked() const {return active()&&!hidden_;}
    void track(bool show){if(active())hidden_=!show;}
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
        hidden_=false;
        return true;
    }
    // A no-cost, permanent horizontal trim calibration. Fin installation
    // is separate, so players who took another upgrade still get a benefit.
    static constexpr double Trim=1.10, MaxSwimPower=1.25*Trim;
    double swimPower(double fin,double size) const {
        return size==1. ? fin*(stage_==Stage::Calibrated?Trim:1.) : 1.;
    }
    void write(std::ostream& out) const {
        if(stage_==Stage::Offer)return;
        if(hidden_)out<<"keel_survey 2 "<<int(stage_)<<" 1\n";
        else out<<"keel_survey 1 "<<int(stage_)<<'\n';
    }
    bool read(std::istream& in){
        int schema=0,stage=0,hidden=0;
        if(!(in>>schema>>stage)||(schema!=1&&schema!=2)||stage<0||stage>int(Stage::Calibrated))return false;
        if(schema==2&&(!(in>>hidden)||hidden<0||hidden>1||
            (hidden&&(stage!=int(Stage::Dive)&&stage!=int(Stage::Return)))))return false;
        in>>std::ws;
        if(!in.eof()||in.bad())return false;
        stage_=static_cast<Stage>(stage);hidden_=hidden!=0;
        return true;
    }
};
}
