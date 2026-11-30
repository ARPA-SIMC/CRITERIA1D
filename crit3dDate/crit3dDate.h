#ifndef CRIT3DDATE_H
#define CRIT3DDATE_H

    #include <string>
    #include <cstdint>

    #ifndef HOUR_SECONDS
        #define HOUR_SECONDS 3600
    #endif

    #ifndef DAY_SECONDS
        #define DAY_SECONDS 86400
    #endif

    class Crit3DDate
    {
    public:
        int day;
        int month;
        int year;

        constexpr Crit3DDate() : day(0), month(0), year(0) {}

        constexpr Crit3DDate(int myDay, int myMonth, int myYear)
            : day(myDay), month(myMonth), year(myYear) {}

        Crit3DDate(const std::string& myDate);

        friend bool operator == (const Crit3DDate& myFirstDate, const Crit3DDate& mySecondDate);
        friend bool operator != (const Crit3DDate& myFirstDate, const Crit3DDate& mySecondDate);
        friend bool operator >  (const Crit3DDate& myFirstDate, const Crit3DDate& mySecondDate);
        friend bool operator >= (const Crit3DDate& myFirstDate, const Crit3DDate& mySecondDate);
        friend bool operator <  (const Crit3DDate& myFirstDate, const Crit3DDate& mySecondDate);
        friend bool operator <= (const Crit3DDate& myFirstDate, const Crit3DDate& mySecondDate);

        friend Crit3DDate& operator ++ (Crit3DDate& myFirstDate);
        friend Crit3DDate& operator -- (Crit3DDate& myFirstDate);

        void setDate(int myDay, int myMonth, int myYear);
        bool isNullDate() const;
        void setNullDate();

        Crit3DDate addDays(int64_t offset) const;
        int64_t daysTo(const Crit3DDate& newDate) const;

        std::string toISOString() const;

        std::string toString() const;
    };


    class Crit3DTime
    {
    public:
        Crit3DDate date;
        int time;               // [s]

        constexpr Crit3DTime() : date(), time(0) {}

        Crit3DTime(const Crit3DDate &myDate, int mySeconds)
            : date{myDate}, time{0}
        {
            if (mySeconds >= 0 && mySeconds < DAY_SECONDS)
                time = mySeconds;
            else
                *this = addSeconds(mySeconds);
        }

        friend bool operator > (const Crit3DTime& myFirstTime, const Crit3DTime& mySecondTime);
        friend bool operator < (const Crit3DTime& myFirstTime, const Crit3DTime& mySecondTime);
        friend bool operator >= (const Crit3DTime& myFirstTime, const Crit3DTime& mySecondTime);
        friend bool operator <= (const Crit3DTime& myFirstTime, const Crit3DTime& mySecondTime);
        friend bool operator == (const Crit3DTime& myFirstTime, const Crit3DTime& mySecondTime);
        friend bool operator != (const Crit3DTime& myFirstTime, const Crit3DTime& mySecondTime);

        Crit3DTime addSeconds(int64_t mySeconds) const;
        bool isEqual(const Crit3DTime&) const;
        bool isNullTime() const;

        void setNullTime();

        bool setFromISOString(const std::string &dateTimeStr);
        bool setFromISOString_fast(const std::string &dateTimeStr);

        int getHour() const;
        int getNearestHour() const;
        int getMinutes() const;
        int getSeconds() const;

        int64_t hourTo(const Crit3DTime &newTime) const;

        std::string toISOString() const;
        std::string toString() const;
    };

    inline constexpr Crit3DDate NO_DATE{};
    inline constexpr Crit3DTime NO_DATETIME{};

    bool isLeapYear(int year);
    int getDaysInMonth(int month, int year);

    int getDoyFromDate(const Crit3DDate& myDate);
    int getMonthFromDoy(int doy,int year);

    Crit3DDate getDateFromDoy(int year, int doy);
    Crit3DDate getDateFromDoyGeneric(int year, int doyOffset);

    Crit3DDate maxDate(const Crit3DDate& myDate1, const Crit3DDate& myDate2);
    Crit3DDate minDate(const Crit3DDate& myDate1, const Crit3DDate& myDate2);

    int64_t difference(const Crit3DDate &firstDate, const Crit3DDate &lastDate);

    int64_t getJulianDay(int day, int month, int year);
    Crit3DDate getDateFromJulianDay(int64_t julianDay);

    int64_t daysTo(const Crit3DDate& firstDate, const Crit3DDate& lastDate);


#endif // CRIT3DDATE_H
