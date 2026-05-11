 #ifndef TIMEHELPERS_H
 #define TIMEHELPERS_H

 #include <Arduino.h>
 #include <DS3231M.h>

/*Return a DS3231M defined datetime of current time*/
DateTime getCurrentDateTime();

/*Return a DS3231M defined DateTime of the given date (Year, Month, Day, Hour, Minute, Second)*/
DateTime makeCustomDateTime(int, int, int, int, int, int);

#endif
