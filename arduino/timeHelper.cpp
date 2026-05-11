#include "timeHelper.hpp"

#include <DS3231M.h>
#include <Arduino.h>

int monthParser(String month) {
  if      (month == "Jan") return 1;
  else if (month == "Feb") return 2;
  else if (month == "Mar") return 3;
  else if (month == "Apr") return 4;
  else if (month == "May") return 5;
  else if (month == "Jun") return 6;
  else if (month == "Jul") return 7;
  else if (month == "Aug") return 8;
  else if (month == "Sep") return 9;
  else if (month == "Oct") return 10;
  else if (month == "Nov") return 11;
  else if (month == "Dec") return 12;
}

DateTime getCurrentDateTime(){
  String date = __DATE__;
  // Serial.println(date);
  int month = monthParser(date.substring(0,3));
  String dayStr = date.substring(3, 7);
  dayStr.trim();
  int day = dayStr.toInt();
  String yearStr = date.substring(7, 11);
  yearStr.trim();
  int year = yearStr.toInt();

  String time = __TIME__;
  // Serial.println(time);
  int hour = time.substring(0,2).toInt();
  int minute = time.substring(3,5).toInt();
  int second = time.substring(6,8).toInt();
  // Serial.print(hour);
  // Serial.print(minute);
  // Serial.print(second);
  // Serial.println();
  return DateTime(year, month, day, hour, minute, second);
}

DateTime makeCustomDateTime(int year, int month, int day, int hour, int minute, int second) {
  return DateTime(year, month, day, hour, minute, second);
}
