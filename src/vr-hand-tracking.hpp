#pragma once
// Optional OpenXR EXT hand-tracking reader. No runtime extension is required
// for controller play, and only current tracked joints can arm a gesture.
#include "vr-scale-comfort.hpp"
#include <openxr/openxr.h>
namespace scalevr {
class XrPinchReader {
    PFN_xrDestroyHandTrackerEXT destroy_{};
    PFN_xrLocateHandJointsEXT locate_{};
    std::array<XrHandTrackerEXT,2> tracker_{};
    template<class T> static T proc(XrInstance i,PFN_xrGetInstanceProcAddr get,const char* name){
        PFN_xrVoidFunction p{};
        if(!get||XR_FAILED(get(i,name,&p)))return nullptr;
        return reinterpret_cast<T>(p);
    }
    template<class T> static T init(XrStructureType type){T value{};value.type=type;return value;}
public:
    XrPinchReader()=default;XrPinchReader(const XrPinchReader&)=delete;
    XrPinchReader& operator=(const XrPinchReader&)=delete;
    ~XrPinchReader(){release();}
    void release(){
        if(destroy_)for(auto& t:tracker_){if(t!=XR_NULL_HANDLE)(void)destroy_(t);t=XR_NULL_HANDLE;}
        destroy_=nullptr;locate_=nullptr;
    }
    bool open(bool enabled,XrInstance instance,XrSystemId system,XrSession session,PFN_xrGetInstanceProcAddr get){
        release();if(!enabled)return false;
        auto properties=proc<PFN_xrGetSystemProperties>(instance,get,"xrGetSystemProperties");
        if(!properties)return false;
        auto support=init<XrSystemHandTrackingPropertiesEXT>(XR_TYPE_SYSTEM_HAND_TRACKING_PROPERTIES_EXT);
        auto base=init<XrSystemProperties>(XR_TYPE_SYSTEM_PROPERTIES);base.next=&support;
        if(XR_FAILED(properties(instance,system,&base))||!support.supportsHandTracking)return false;
        auto create=proc<PFN_xrCreateHandTrackerEXT>(instance,get,"xrCreateHandTrackerEXT");
        destroy_=proc<PFN_xrDestroyHandTrackerEXT>(instance,get,"xrDestroyHandTrackerEXT");
        locate_=proc<PFN_xrLocateHandJointsEXT>(instance,get,"xrLocateHandJointsEXT");
        if(!create||!destroy_||!locate_){release();return false;}
        for(std::size_t i=0;i<2;++i){
            auto ci=init<XrHandTrackerCreateInfoEXT>(XR_TYPE_HAND_TRACKER_CREATE_INFO_EXT);
            ci.hand=i?XR_HAND_RIGHT_EXT:XR_HAND_LEFT_EXT;ci.handJointSet=XR_HAND_JOINT_SET_DEFAULT_EXT;
            if(XR_FAILED(create(session,&ci,&tracker_[i]))){release();return false;}
        }
        return true;
    }
    std::array<std::optional<PinchHand>,2> sample(XrSpace space,XrTime time)const{
        std::array<std::optional<PinchHand>,2> hands{};
        if(!locate_)return hands;
        for(std::size_t i=0;i<2;++i){
            if(tracker_[i]==XR_NULL_HANDLE)continue;
            std::array<XrHandJointLocationEXT,XR_HAND_JOINT_COUNT_EXT> joints{};
            auto input=init<XrHandJointsLocateInfoEXT>(XR_TYPE_HAND_JOINTS_LOCATE_INFO_EXT);
            input.baseSpace=space;input.time=time;
            auto out=init<XrHandJointLocationsEXT>(XR_TYPE_HAND_JOINT_LOCATIONS_EXT);
            out.jointCount=uint32_t(joints.size());out.jointLocations=joints.data();
            if(XR_FAILED(locate_(tracker_[i],&input,&out))||!out.isActive)continue;
            constexpr XrSpaceLocationFlags position=XR_SPACE_LOCATION_POSITION_VALID_BIT|XR_SPACE_LOCATION_POSITION_TRACKED_BIT;
            constexpr XrSpaceLocationFlags rotation=XR_SPACE_LOCATION_ORIENTATION_VALID_BIT|XR_SPACE_LOCATION_ORIENTATION_TRACKED_BIT;
            const auto& thumb=joints[XR_HAND_JOINT_THUMB_TIP_EXT];
            const auto& index=joints[XR_HAND_JOINT_INDEX_TIP_EXT];
            const auto& wrist=joints[XR_HAND_JOINT_WRIST_EXT];
            if((thumb.locationFlags&position)!=position||(index.locationFlags&position)!=position||
               (wrist.locationFlags&(position|rotation))!=(position|rotation))continue;
            const auto vec=[](XrVector3f v){return Vec{v.x,v.y,v.z};};
            const auto q=wrist.pose.orientation;
            const double norm=double(q.x)*q.x+double(q.y)*q.y+double(q.z)*q.z+double(q.w)*q.w;
            if(!std::isfinite(norm)||norm<.5||norm>1.5)continue;
            const PinchHand hand{vec(thumb.pose.position),vec(index.pose.position),
                {vec(wrist.pose.position),{q.x,q.y,q.z,q.w}}};
            if(finite(hand.thumb)&&finite(hand.index)&&finite(hand.wrist.position))hands[i]=hand;
        }
        return hands;
    }
};
}
