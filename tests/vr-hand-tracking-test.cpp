#include "../src/vr-hand-tracking.hpp"
#include <cassert>
#include <cstring>
#include <iostream>
namespace {
unsigned created{},destroyed{},located{};bool supported=true,tracked=true,failRight=false;
XRAPI_ATTR XrResult XRAPI_CALL properties(XrInstance,XrSystemId,XrSystemProperties* p){
    auto* h=static_cast<XrSystemHandTrackingPropertiesEXT*>(p->next);
    assert(h&&h->type==XR_TYPE_SYSTEM_HAND_TRACKING_PROPERTIES_EXT);h->supportsHandTracking=supported;return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL create(XrSession,const XrHandTrackerCreateInfoEXT* ci,XrHandTrackerEXT* out){
    assert(ci->handJointSet==XR_HAND_JOINT_SET_DEFAULT_EXT);
    if(failRight&&ci->hand==XR_HAND_RIGHT_EXT)return XR_ERROR_RUNTIME_FAILURE;
    ++created;*out=reinterpret_cast<XrHandTrackerEXT>(std::uintptr_t(ci->hand==XR_HAND_LEFT_EXT?1:2));return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL destroy(XrHandTrackerEXT t){assert(t);++destroyed;return XR_SUCCESS;}
XRAPI_ATTR XrResult XRAPI_CALL locate(XrHandTrackerEXT t,const XrHandJointsLocateInfoEXT*,XrHandJointLocationsEXT* out){
    ++located;assert(out->jointCount==XR_HAND_JOINT_COUNT_EXT);out->isActive=XR_TRUE;
    const float side=reinterpret_cast<std::uintptr_t>(t)==1?-.15f:.15f;
    for(XrHandJointEXT j:{XR_HAND_JOINT_THUMB_TIP_EXT,XR_HAND_JOINT_INDEX_TIP_EXT,XR_HAND_JOINT_WRIST_EXT}){
        auto& v=out->jointLocations[j];
        v.locationFlags=tracked?(XR_SPACE_LOCATION_POSITION_VALID_BIT|XR_SPACE_LOCATION_POSITION_TRACKED_BIT|
            XR_SPACE_LOCATION_ORIENTATION_VALID_BIT|XR_SPACE_LOCATION_ORIENTATION_TRACKED_BIT):XR_SPACE_LOCATION_POSITION_VALID_BIT;
        v.pose.orientation.w=1;v.pose.position={side,j==XR_HAND_JOINT_INDEX_TIP_EXT?.015f:0.f,0};
    }
    return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL resolve(XrInstance,const char* name,PFN_xrVoidFunction* out){
    if(!std::strcmp(name,"xrGetSystemProperties"))*out=reinterpret_cast<PFN_xrVoidFunction>(properties);
    else if(!std::strcmp(name,"xrCreateHandTrackerEXT"))*out=reinterpret_cast<PFN_xrVoidFunction>(create);
    else if(!std::strcmp(name,"xrDestroyHandTrackerEXT"))*out=reinterpret_cast<PFN_xrVoidFunction>(destroy);
    else if(!std::strcmp(name,"xrLocateHandJointsEXT"))*out=reinterpret_cast<PFN_xrVoidFunction>(locate);
    else return XR_ERROR_FUNCTION_UNSUPPORTED;
    return XR_SUCCESS;
}
}
int main(){
    scalevr::XrPinchReader reader;
    assert(!reader.open(false,XR_NULL_HANDLE,1,XR_NULL_HANDLE,resolve)&&created==0);
    supported=false;assert(!reader.open(true,XR_NULL_HANDLE,1,XR_NULL_HANDLE,resolve)&&created==0);
    supported=true;failRight=true;
    assert(!reader.open(true,XR_NULL_HANDLE,1,XR_NULL_HANDLE,resolve)&&created==1&&destroyed==1);
    failRight=false;assert(reader.open(true,XR_NULL_HANDLE,1,XR_NULL_HANDLE,resolve)&&created==3);
    const auto current=reader.sample(XR_NULL_HANDLE,1);
    assert(current[0]&&current[1]&&located==2);
    tracked=false;auto lost=reader.sample(XR_NULL_HANDLE,2);
    assert(!lost[0]&&!lost[1]&&located==4);
    reader.release();assert(destroyed==3&&!reader.sample(XR_NULL_HANDLE,3)[0]);
    std::cout<<"PASS optional tracked-hand runtime capability, rollback, current joint flags and loss (mock runtime)\n";
}
