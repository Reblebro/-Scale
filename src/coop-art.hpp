#pragma once
#include "render.hpp"
namespace scale::coop_art {
inline Geometry avatar(unsigned pose){
            Geometry g;
            const double h=pose==1?.91:1.5;
            const Color suit{.31f,.39f,.43f},joint{.19f,.24f,.27f},visor{.12f,.65f,.68f};
            const double hip=h*.43,shoulder=h*.73,head=h*.90;
            for(double x:{-.105,.105}){
                g.tube({x,.12,.012},{x+(x>0?.017:-.017),hip*.51,0},.062,SuitWeaveTexture,suit,16);
                g.stone({x,hip*.51,-.018},.068,SuitArmorTexture,joint,8,16);
                g.tube({x,hip*.51,0},{x,hip,0},.083,SuitWeaveTexture,suit,16);
                g.stone({x,.11,-.045},.071,SuitRubberTexture,joint,8,16);
                g.box({x-.068,0,-.13},{x+.068,.095,.075},SuitRubberTexture,joint);
                g.box({x-.055,.13,-.084},{x+.055,hip*.48,-.044},SuitArmorTexture,suit);
            }
            g.tube({0,hip-.035,.015},{0,shoulder+.015,.015},.174,SuitWeaveTexture,suit,18);
            g.stone({0,hip+.06,.012},.15,SuitWeaveTexture,suit,8,18);
            g.box({-.155,hip+.13,-.11},{.155,shoulder+.015,-.065},SuitArmorTexture,suit);
            g.box({-.09,shoulder-.10,-.122},{.09,shoulder-.055,-.11},SuitLightTexture,visor);
            for(double side:{-1.,1.}){
                g.stone({side*.175,shoulder,0},.086,SuitArmorTexture,suit,8,18);
                g.tube({side*.185,shoulder,0},{side*.238,hip+.17,-.018},.05,SuitWeaveTexture,suit,16);
                g.stone({side*.238,hip+.17,-.018},.051,SuitRubberTexture,joint,7,12);
                g.tube({side*.238,hip+.17,-.02},{side*.257,hip+.055,-.045},.048,SuitArmorTexture,suit,16);
                g.stone({side*.257,hip+.045,-.045},.049,SuitRubberTexture,joint,8,14);
            }
            g.tube({0,shoulder+.025,0},{0,head-.08,0},.072,SuitRubberTexture,joint,16);
            g.stone({0,head,0},.135,SuitArmorTexture,suit,13,24);
            g.stone({0,head+.012,-.063},.105,RifleLensTexture,visor,12,24);
            g.box({-.16,hip+.14,.12},{.16,shoulder+.015,.205},SuitArmorTexture,joint);
            for(double side:{-1.,1.}){
                g.tube({side*.112,hip+.13,.199},{side*.112,shoulder+.005,.199},.035,SuitWeaveTexture,suit,12);
                g.box({side*.09-.018,shoulder-.012,.214},{side*.09+.018,shoulder+.025,.23},SuitLightTexture,visor);
            }
            g.tube({-.16,shoulder+.015,.19},{.16,shoulder+.015,.19},.021,SuitArmorTexture,suit,12);
    return g;
}
inline std::array<Geometry,3> radios(){
    std::array<Geometry,3> result;
        const Color bronze{.61f,.32f,.13f},black{.13f,.17f,.19f},metal{.36f,.43f,.44f},glass{.23f,.85f,.64f};
        for(unsigned tier=0;tier<2;++tier){
            Geometry g;const double w=tier?.12:.084,h=tier?.29:.23,d=tier?.055:.044;
            g.box({-w,0,-d},{w,h,d},SuitRubberTexture,black);
            g.box({-w*.91,.018,-d-.003},{w*.91,h-.014,d+.003},BrassTexture,bronze);
            g.box({-w*.82,.035,d+.005},{w*.82,h-.024,d+.015},SuitArmorTexture,metal);
            for(double x:{-w*.88,w*.88})for(double y:{.025,h-.025})
                g.stone({x,y,d+.015},.009,BrassTexture,black,5,10);
            g.box({-w*.66,h*.55,d+.016},{w*.66,h*.81,d+.025},RifleLensTexture,{.06f,.21f,.19f});
            for(unsigned i=0;i<4;++i)g.box({-w*.52+i*w*.29,h*.59,d+.026},{-w*.35+i*w*.29,h*.67+i*.008,d+.029},SuitLightTexture,glass);
            for(unsigned i=0;i<6;++i)g.box({-w*.66,.045+i*.013,d+.016},{w*.66,.049+i*.013,d+.022},SuitRubberTexture,black);
            g.tube({w*.54,h,0},{w*.54,h+.16,0},.012,BrassTexture,bronze,12);
            g.tube({w*.54,h+.10,0},{w*.54,h+.22,0},.008,SuitRubberTexture,black,12);
            g.tube({-w*.52,h,0},{-w*.52,h+.026,0},.027,Stone,black,16);
            g.box({-w-.012,h*.35,-.025},{-w,h*.65,.022},SuitRubberTexture,black);
            if(tier){
                for(double x:{-w*.49,w*.49}){
                    g.tube({x,.103,d+.018},{x,.17,d+.018},.019,RifleLensTexture,{.8f,.42f,.12f},16);
                    g.tube({x,.106,d+.021},{x,.165,d+.021},.009,GateEnergyTexture,{.54f,.94f,.82f},12);
                }
                g.stone({0,.035,d+.02},.018,NorthGlowTexture,{.8f,.28f,.10f},8,12);
            }
            result[tier]=std::move(g);
        }
        Geometry tower;
        tower.box({-.52,0,-.52},{.52,.18,.52},Stone,{.37f,.36f,.32f});
        tower.box({-.36,.18,-.30},{.36,.88,.30},SuitArmorTexture,metal);
        tower.box({-.29,.29,.31},{.29,.74,.345},BrassTexture,bronze);
        for(double x:{-.17,0.,.17}){
            tower.tube({x,.36,.355},{x,.65,.355},.069,RifleLensTexture,{.6f,.36f,.14f},16);
            tower.tube({x,.4,.37},{x,.63,.37},.034,GateEnergyTexture,{.36f,.87f,.63f},12);
            tower.tube({x,.32,.355},{x,.39,.355},.078,BrassTexture,bronze,12);
        }
        tower.tube({0,.88,0},{0,2.61,0},.038,BrassTexture,bronze,16);
        for(double side:{-1.,1.}){
            tower.tube({side*.34,.20,0},{0,2.15,0},.025,SuitArmorTexture,metal,10);
            tower.tube({0,1.31,0},{side*.79,1.31,0},.025,BrassTexture,bronze,10);
            tower.tube({0,2.05,0},{side*.52,2.05,0},.018,BrassTexture,bronze,10);
            tower.stone({side*.79,1.31,0},.047,GateEnergyTexture,glass,8,12);
            tower.tube({side*.52,2.05,0},{side*.52,2.40,0},.018,SuitRubberTexture,black,10);
        }
        tower.stone({0,2.61,0},.069,GateEnergyTexture,glass,12,16);
    result[2]=std::move(tower);return result;
}
}
