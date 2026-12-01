#pragma once
#include <EuroScopePlugIn.h>
#include <GdiPlus.h>
#include <algorithm>
#include <map>
#include <string>
#include <time.h>
#include <vector>

#define _USE_MATH_DEFINES
#include "AircraftTypeLookup.hpp"
#include "CallsignLookup.hpp"
#include "ColorManager.h"
#include "Config.hpp"
#include "Constant.hpp"
#include "HttpHelper.hpp"
#include "InsetWindow.h"
#include "Logger.h"
#include "Rimcas.hpp"
#include "UKCPIntegration.hpp"
#include <asio/io_service.hpp>
#include <filesystem>
#include <iostream>
#include <math.h>
#include <memory>
#include <thread>


using namespace std;
using namespace Gdiplus;
using namespace EuroScopePlugIn;
namespace fs = std::filesystem;

namespace SMRSharedData {
static vector<string> ReleasedTracks;
static vector<string> ManuallyCorrelated;
}; // namespace SMRSharedData

namespace SMRPluginSharedData {
static asio::io_service io_service;
extern UKCPIntegration* ukcpIntegration; // The TCP handler is a shared resource
}

using namespace SMRSharedData;

class CSMRRadar : public EuroScopePlugIn::CRadarScreen {
public:
  CSMRRadar();
  virtual ~CSMRRadar();

  static map<string, string> vStripsStands;

  bool BLINK = false;

  map<string, POINT> TagsOffsets;

  vector<string> Active_Arrivals;

  clock_t clock_init, clock_final;

  COLORREF SMR_TARGET_COLOR = RGB(255, 242, 73);
  COLORREF SMR_H1_COLOR = RGB(0, 255, 255);
  COLORREF SMR_H2_COLOR = RGB(0, 219, 219);
  COLORREF SMR_H3_COLOR = RGB(0, 183, 183);

  typedef struct tagPOINT2 {
    double x;
    double y;
  } POINT2;

  struct Patatoide_Points {
    map<int, POINT2> points;
    map<int, POINT2> History_one_points;
    map<int, POINT2> History_two_points;
    map<int, POINT2> History_three_points;
  };

  map<const char *, Patatoide_Points> Patatoides;

  map<string, bool> ClosedRunway;

  char DllPathFile[_MAX_PATH];
  string DllPath;
  string ConfigPath;
  CCallsignLookup *Callsigns = nullptr;
  CAircraftTypeLookup *AircraftTypes = nullptr;
  CColorManager *ColorManager;

  map<string, bool> ShowLists;
  map<string, RECT> ListAreas;

  map<int, bool> appWindowDisplays;
  bool wipAreasActive = true;

  map<string, CRect> tagAreas;
  map<string, double> TagAngles;
  map<string, int> TagLeaderLineLength;

  bool QDMenabled = false;
  bool QDMSelectEnabled = false;
  POINT QDMSelectPt;
  POINT QDMmousePt;

  bool ColorSettingsDay = true;

  bool isLVP = false;
  bool detailedRIMCAS = true;

  // Departure Timer Window settings
  bool showDepartureWindow = true;
  int departureDisplayDuration = 300; // 5 minutes in seconds (default)
  bool depWindowShowCallsign = true;
  bool depWindowShowDest = true;
  bool depWindowShowAcType = true;
  bool depWindowShowWake = true;
  bool depWindowShowFreq = true;
  bool depWindowShowTime = true;
  // One departure window per runway, keyed by "<airport>_<runway>"
  map<string, RECT> DepartureWindowAreas;
  clock_t monitorVisualPreviewUntil = 0;

  map<string, RECT> TimePopupAreas;

  map<int, string> TimePopupData;
  multimap<string, string> AcOnRunway;
  map<string, bool> ColorAC;

  map<string, CRimcas::RunwayAreaType> RunwayAreas;

  map<string, RECT> MenuPositions;
  map<string, bool> DisplayMenu;

  map<string, clock_t> RecentlyAutoMovedTags;

  CRimcas *RimcasInstance = nullptr;
  CConfig *CurrentConfig = nullptr;

  map<int, Gdiplus::Font *> customFonts;
  int currentFontSize = 1;

  map<string, CPosition> AirportPositions;

  bool Afterglow = true;

  int Trail_Gnd = 4;
  int Trail_App = 4;
  int PredictedLength = 0;

  bool showAircraftType = true;
  bool showSID = true;
  bool showWakeTurb = true;

  bool NeedCorrelateCursor = false;
  bool ReleaseInProgress = false;
  bool AcquireInProgress = false;

  multimap<string, string> DistanceTools;
  bool DistanceToolActive = false;
  pair<string, string> ActiveDistance;

  vector<vector<CPosition>> wipAreas;

  //----
  // Tag types
  //---

  enum TagTypes { Departure, Arrival, Airborne, Uncorrelated };

  string ActiveAirport = "EGKK";

  inline string getActiveAirport() { return ActiveAirport; }

  inline string setActiveAirport(string value) { return ActiveAirport = value; }

  //---GenerateTagData--------------------------------------------

  static map<string, string>
  GenerateTagData(CRadarTarget Rt, CFlightPlan fp, bool isAcCorrelated,
                  bool isProMode, int TransitionAltitude, bool useSpeedForGates,
                  string ActiveAirport, bool showAircraftType, bool showSID,
                  bool showWakeTurb);

  //---IsCorrelatedFuncs---------------------------------------------

  inline virtual bool IsCorrelated(CFlightPlan fp, CRadarTarget rt) {

    if (CurrentConfig->getActiveProfile()["filters"]["pro_mode"]["enable"]
            .GetBool()) {
      if (fp.IsValid()) {
        bool isCorr = false;
        if (strcmp(fp.GetControllerAssignedData().GetSquawk(),
                   rt.GetPosition().GetSquawk()) == 0) {
          isCorr = true;
        }

        if (CurrentConfig
                ->getActiveProfile()["filters"]["pro_mode"]
                                    ["accept_pilot_squawk"]
                .GetBool()) {
          isCorr = true;
        }

        if (isCorr) {
          const Value &sqs =
              CurrentConfig->getActiveProfile()["filters"]["pro_mode"]
                                               ["do_not_autocorrelate_squawks"];
          for (SizeType i = 0; i < sqs.Size(); i++) {
            if (strcmp(rt.GetPosition().GetSquawk(), sqs[i].GetString()) == 0) {
              isCorr = false;
              break;
            }
          }
        }

        if (std::find(ManuallyCorrelated.begin(), ManuallyCorrelated.end(),
                      rt.GetSystemID()) != ManuallyCorrelated.end()) {
          isCorr = true;
        }

        if (std::find(ReleasedTracks.begin(), ReleasedTracks.end(),
                      rt.GetSystemID()) != ReleasedTracks.end()) {
          isCorr = false;
        }

        return isCorr;
      }

      return false;
    } else {
      // If the pro mode is not used, then the AC is always correlated
      return true;
    }
  };

  //---CorrelateCursor--------------------------------------------

  virtual void CorrelateCursor();

  //---LoadCustomFont--------------------------------------------

  virtual void LoadCustomFont();

  //---LoadProfile--------------------------------------------

  virtual void LoadProfile(string profileName);

  //---OnAsrContentLoaded--------------------------------------------

  virtual void OnAsrContentLoaded(bool Loaded);

  //---OnAsrContentToBeSaved------------------------------------------

  virtual void OnAsrContentToBeSaved();

  //---OnRefresh------------------------------------------------------

  virtual void OnRefresh(HDC hDC, int Phase);

  //---OnClickScreenObject-----------------------------------------

  virtual void OnClickScreenObject(int ObjectType, const char *sObjectId,
                                   POINT Pt, RECT Area, int Button);

  //---OnMoveScreenObject---------------------------------------------

  virtual void OnMoveScreenObject(int ObjectType, const char *sObjectId,
                                  POINT Pt, RECT Area, bool Released);

  //---OnOverScreenObject---------------------------------------------

  virtual void OnOverScreenObject(int ObjectType, const char *sObjectId,
                                  POINT Pt, RECT Area);

  //---OnCompileCommand-----------------------------------------

  virtual bool OnCompileCommand(const char *sCommandLine);
  virtual void ResetMonitorVisuals();

  //---RefreshAirportActivity---------------------------------------------

  virtual void RefreshAirportActivity(void);

  //---OnRadarTargetPositionUpdate---------------------------------------------

  virtual void OnRadarTargetPositionUpdate(CRadarTarget RadarTarget);

  //---OnFlightPlanDisconnect---------------------------------------------

  virtual void OnFlightPlanDisconnect(CFlightPlan FlightPlan);

  virtual bool isVisible(CRadarTarget rt) {
    CRadarTargetPositionData RtPos = rt.GetPosition();
    int radarRange =
        CurrentConfig->getActiveProfile()["filters"]["radar_range_nm"].GetInt();
    int altitudeFilter =
        CurrentConfig->getActiveProfile()["filters"]["hide_above_alt"].GetInt();
    int speedFilter =
        CurrentConfig->getActiveProfile()["filters"]["hide_above_spd"].GetInt();
    bool isAcDisplayed = true;

    if (AirportPositions[getActiveAirport()].DistanceTo(RtPos.GetPosition()) >
        radarRange)
      isAcDisplayed = false;

    if (altitudeFilter != 0) {
      if (RtPos.GetPressureAltitude() > altitudeFilter)
        isAcDisplayed = false;
    }

    if (speedFilter != 0) {
      if (RtPos.GetReportedGS() > speedFilter)
        isAcDisplayed = false;
    }

    return isAcDisplayed;
  }

  //---Haversine---------------------------------------------
  // Heading in deg, distance in m
  const double PI = (double)M_PI;

  inline virtual CPosition Haversine(CPosition origin, double heading,
                                     double distance) {

    CPosition newPos;

    double d = (distance * 0.00053996) / 60 * PI / 180;
    double trk = DegToRad(heading);
    double lat0 = DegToRad(origin.m_Latitude);
    double lon0 = DegToRad(origin.m_Longitude);

    double lat = asin(sin(lat0) * cos(d) + cos(lat0) * sin(d) * cos(trk));
    double lon =
        cos(lat) == 0
            ? lon0
            : fmod(lon0 + asin(sin(trk) * sin(d) / cos(lat)) + PI, 2 * PI) - PI;

    newPos.m_Latitude = RadToDeg(lat);
    newPos.m_Longitude = RadToDeg(lon);

    return newPos;
  }

  inline virtual float randomizeHeading(float originHead) {
    return float(fmod(originHead + float((rand() % 5) - 2), 360));
  }

  // IsPointInPolygon

  static bool IsPointInPolygon(const CPosition &point,
                               const std::vector<CPosition> &polygon) {
    int n = polygon.size();
    bool inside = false;

    for (int i = 0, j = n - 1; i < n; j = i++) {
      if (((polygon[i].m_Longitude > point.m_Longitude) !=
           (polygon[j].m_Longitude > point.m_Longitude)) &&
          (point.m_Latitude <
           (polygon[j].m_Latitude - polygon[i].m_Latitude) *
                   (point.m_Longitude - polygon[i].m_Longitude) /
                   (polygon[j].m_Longitude - polygon[i].m_Longitude) +
               polygon[i].m_Latitude)) {
        inside = !inside;
      }
    }

    return inside;
  }

  //---GetBottomLine---------------------------------------------

  virtual string GetBottomLine(const char *Callsign);

  //---LineIntersect---------------------------------------------

  /*inline virtual POINT getIntersectionPoint(POINT lineA, POINT lineB, POINT
  lineC, POINT lineD) {

          double x1 = lineA.x;
          double y1 = lineA.y;
          double x2 = lineB.x;
          double y2 = lineB.y;

          double x3 = lineC.x;
          double y3 = lineC.y;
          double x4 = lineD.x;
          double y4 = lineD.y;

          POINT p = { 0, 0 };

          double d = (x1 - x2) * (y3 - y4) - (y1 - y2) * (x3 - x4);
          if (d != 0) {
                  double xi = ((x3 - x4) * (x1 * y2 - y1 * x2) - (x1 - x2) * (x3
  * y4 - y3 * x4)) / d; double yi = ((y3 - y4) * (x1 * y2 - y1 * x2) - (y1 - y2)
  * (x3 * y4 - y3 * x4)) / d;

                  p = { (int)xi, (int)yi };

          }
          return p;
  }*/

  //---OnFunctionCall-------------------------------------------------

  virtual void OnFunctionCall(int FunctionId, const char *sItemString, POINT Pt,
                              RECT Area);

  //---OnAsrContentToBeClosed-----------------------------------------

  void CSMRRadar::EuroScopePlugInExitCustom();

  //  This gets called before OnAsrContentToBeSaved()
  // -> we can't delete CurrentConfig just yet otherwise we can't save the
  // active profile
  inline virtual void OnAsrContentToBeClosed(void) {
    Logger::info("OnAsrContentToBeClosed: screen " +
                 std::to_string((uintptr_t)this) +
                 " closing, deleting RimcasInstance=" +
                 std::to_string((uintptr_t)RimcasInstance));
    delete RimcasInstance;
    // delete CurrentConfig;
    delete this;
  };
};
