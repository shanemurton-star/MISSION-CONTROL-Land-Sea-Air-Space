/* Isolated MissionControl host feasibility port of ITU-R-HF commit
 * 82017594a1c6cacfaa7e86954c4ae7b3a5825a3d. See NOTICE.md.
 * Not compiled into active firmware. */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>

// Local includes
#include "Common.h"
#include "P533.h"
// End local includes

void CalculateCPParameters( struct PathData *path, struct ControlPt *here) {
    if (path->hf_yield) path->hf_yield(path->hf_yield_context);

	/*
	 
	  CalculateCPParameters() finds the ionosheric parameters foF2 and M3kF2 for the high (SSN = 100) and low (SSN = 0), the gyrofrequency and magnetic dip at 100 and 300 km 
	 		and the solar parameters for the control point. The ionospheric parameters are determined by the bi-linear interpolation method in P.1144-3 (2001) 
	 		and linear interpolation by the desired SSN (Found in path->SSN - the user selected SSN) the routine determines the foF2 and M3F2 at the point of interest. 
	 		This routine further determines foE at the point of interest. 
	 
	 		INPUT
	 			struct PathData *path
	 			struct ControlPt *here - This is a pointer to the control point of interest.
	 
	 		OUTPUT
	 			There are four subroutines in this program that calculate the parameters for 
	 			the control point. Which subroutine calulates which parameter is summarized below
	 
	 			via IonosphericParameters()
	 				here->foF2 - Critical frequency of the F2 layer
	 				here->M3kF2 - Critical frequency of the F2 layer for 3000 km
	 			via FindFoE()
	 				here->foE - Critical frequency fo the E layer
	 				here->ltime - Local time
	 			via magfit()
	 				here->dip[2] - Magnetic dip calculated at 100 and 300 km
	 				here->fH[2] - Gyrofreqency calculated at 100 and 300 km
	 			via SolarParameters() 
	 				here->Sun.ha - Hour angle (radians)
	 				here->Sun.sha -  Sunrise/Sunset hour angle (radians)
	 				here->Sun.sza - Solar zenith angle (radians)
	  				here->Sun.decl - Solar declination (radians)
	  				here->Sun.eot- Equation of time (minutes)
	 				here->Sun.lsr - local sunrise (hours)
	 				here->Sun.lsn - local solar noon (hours)
	 				here->Sun.lss - local sunset (hours)
	 
	 		SUBROUTINES
				IonosphericParameters()
				SolarParameters()
				FindfoE()
				magfit()

	 */

	/*
	 * Find the ionospheric parameters foF2 and M3kF2 at the control point here.
	 * If here is not on a grid point then use bilinear interpolation.
	 */

    hf_ionosphere_parameters_t parameters;
    if (!hf_ionosphere_parameters(path->hf_ionosphere, here->L.lat, here->L.lng,
            path->hour, min(path->SSN, MAXSSN), &parameters))
        longjmp(*path->hf_abort, 1);
    here->foF2 = parameters.fo_f2;
    here->M3kF2 = parameters.m3000_f2;

	/*
	 * Calculate the solar parameters. 
	 * These parametres are used in the MedianSkywaveFieldStrengthLong() calculation. Because this 
	 * routine determines the control point parameters for all methods, find the solar parameters now
	 * before entering the conditional loop for the foE calculation.
	 */
	// Find the solar parameters for the control point.
	SolarParameters(here, path->month, (double)path->hour);
		
	/*
	 * Calculate foE by the method outlined in P.1239-2. 
	 */
	FindfoE(here, path->month, path->hour, path->SSN);

	/* 
	 * At each control point the gyrofrequency and magnetic dip must also be calculated.
	 * The calculation is done at two heights: 
	 *		height = 300 km is for the determination of MUF and the long path (> 9000 km).
     *      height = 100 km is used in the determination of absorption on the int paths (< 9000 km).
	 */

    /* Magfit reads only L and the fixed height, and writes only dip/fH.
     * Preserve all time-dependent solar/ionosphere work above. Exact bitwise
     * coordinates avoid merging signed zero or nearby geographic positions.
     * The exclusive workspace is reset by hf_port_calculate for every job. */
    struct hf_port_workspace *workspace = path->hf_workspace;
    for (unsigned i = 0; i < workspace->magnetic_count; ++i) {
        struct hf_port_magnetic_entry *entry = &workspace->magnetic[i];
        if (!memcmp(&entry->location.lat, &here->L.lat, sizeof(double)) &&
            !memcmp(&entry->location.lng, &here->L.lng, sizeof(double))) {
            memcpy(here->dip, entry->dip, sizeof(here->dip));
            memcpy(here->fH, entry->fH, sizeof(here->fH));
            ++workspace->magnetic_hits;
            return;
        }
    }
    magfit(here, 100.00);
    magfit(here, 300.00);
    struct hf_port_magnetic_entry *entry = &workspace->magnetic[workspace->magnetic_next];
    entry->location = here->L;
    memcpy(entry->dip, here->dip, sizeof(here->dip));
    memcpy(entry->fH, here->fH, sizeof(here->fH));
    workspace->magnetic_next = (workspace->magnetic_next + 1) % HF_PORT_MAG_CACHE;
    if (workspace->magnetic_count < HF_PORT_MAG_CACHE) ++workspace->magnetic_count;
    ++workspace->magnetic_misses;

	return;
}

void FindfoE(struct ControlPt *here, int month, int hour, int SSN) {

	/* 
	 
	  FindFoE() - Determines the critical frequency of the E-layer, foE, by the method in 
	  		ITU-R P.1239. This routine assumes that the solar parameters have been calculated 
	 		for the control point before execution.
	  		
	 		INPUT
	 			struct ControlPt *here
	 			int month
	 			int hour
	 			int SSN
	 
	 		OUTPUT
	 			here->foE critical frequency of the E-layer determined for the control point here
	 
	 		SUBROUTINES
				None

	 */
	 
	// Temps for the calculation of foE
	double A;			// solar activity factor
	double B;			// seasonal factor
	double phi;			// monthly mean 10.7 cm solar radio flux
	double M, N;

	//warning C4189: 'day15th': local variable is initialized but not referenced
	//int day15th[12] = {15,46,74,105,135,166,196,227,258,288,319,349}; // 15th day of each month;
	
	double C;			// main latitude factor
	double X, Y;		// temps
	double D;			// time-of-day factor
	double dsza;		// delta solar zenith angle
	double p, h;		// coefficients
	// End of Temporary Variables

	// Restrict the ssn to 160
	SSN = min(SSN, MAXSSN);
	 
	/*
	 * Now find the foE for the control point "here"
	 * There are four parts to the calculation 
	 *		A = solar activity factor
	 *		B = seasonal factor
	 *		C = main latitude factor
	 *		D = time-of-day factor
	 */
	/* 
	 * Calculation for A : solar activity factor
	 * First find phi sub 12 (phi) by eqn (2) in P.1239-2 (2009)
	 */
	phi = 63.7 + 0.728*SSN + 0.00089*pow(SSN, 2);
	A = 1.0 + 0.0094*(phi - 66.0); 

	/*
	 * Calculation for B : seasonal factor
	 */

	if(fabs(here->L.lat) < 32.0*D2R) {
		M = - 1.93 + 1.92*cos(here->L.lat);
	}
	else { // fabs(here->L.lat) >= 32*D2R
		M = 0.11 - 0.49*cos(here->L.lat);
	}

    if(fabs(here->L.lat - here->Sun.decl) < 80.0*D2R) {
		N = here->L.lat - here->Sun.decl;
	}
	else {
		N = 80.0*D2R;
	}

    B = pow(cos(N), M);

	/* 
	 * Calculation for C : main latitude factor
	 */

	if(fabs(here->L.lat) < 32.0*D2R) { 
		X = 23.0;
		Y = 116.0;
	}
	else { // fabs(here->L.lat) >= 32*D2R
		X = 92.0;
		Y = 35.0;
	}
    C = X + Y*cos(here->L.lat);

	/*
	 * Calculation of D : time-of-day factor
	 */

	// In each case in determining D from the solar zentih angle (here->sza) the p exponent is determined the same
	if(fabs(here->L.lat) <= 12.0*D2R) {		
		p = 1.31;
	}
	else { // fabs(here->L.lat) > 12*D2R
		p = 1.2;
	}

    // Now calculate D conditional on the solar zenith angle (here->sza)
	if(here->Sun.sza <= 73.0*D2R) {
		D = pow(cos(here->Sun.sza),p);
	}
	else if ((here->Sun.sza > 73.0*D2R) && (here->Sun.sza  < PI/2.0)) { // Twilight is 90 degrees
		dsza = 6.27e-13*pow((here->Sun.sza*R2D - 50.0),8.0)*D2R;
		D = pow((cos(here->Sun.sza - dsza)),p);
	}
	else { // (here->sza >= 90.0*D2R )
		// In this case local sunset and sunrise must be known.
		// Find h the number of hours after sunset
		hour = (hour + 1) % 24; // Adjust time and roll over
		if((here->Sun.lss >= here->Sun.lsr) && (hour >= here->Sun.lss) && (hour >= here->Sun.lsr)) {
			h = hour - here->Sun.lss;
		}
		else if((here->Sun.lss < here->Sun.lsr) && (hour >= here->Sun.lss) && (hour < here->Sun.lsr)) {
			h = hour - here->Sun.lss;
		}
		else if((here->Sun.lss >= here->Sun.lsr) && (hour < here->Sun.lss) && (hour < here->Sun.lsr)) {
			h = 24.0 - here->Sun.lss + hour;
		}
		else {
			h = 0.0;
		}

        // If it is night determine if here is in a polar region and during a period of polar winter
		// The Norwegian territory of Svalbad is known to experiences a civil polar night lasting 
		// from about 11 November until 30 January. 
		// Civil Polar night is when the sun is 6 degrees below the horizon. 
		// Because the arctic circle is at 66.5622 degrees, civil twilight would be 72.5622 degrees. Although civil twilight is chosen here,
		// the precise angle of ionospheric twilight is open to debate. Half the month of November to the 1st of February experiences polar 
		// night. This program works on median months, so polar night will be defined as ...
		if(((here->L.lat > 72.5622*D2R) && ((month == NOV) || (month == DEC) || (month == JAN))) 
										||
		   ((here->L.lat < 72.5622*D2R) && ((month == MAY) || (month == JUN) || (month == JUL)))) {
			// Northern hemisphere polar winter || Southern hemisphere polar winter
			D = pow(0.072,p)*exp(25.2 - 0.28*here->Sun.sza*R2D);
		}
		else {
			// Choose the larger of the two calculations
			D = max((pow(0.072,p)*exp(-1.4*h)), (pow(0.072,p)*exp(25.2 - 0.28*here->Sun.sza*R2D)));
		}
    }

    // Choose the larger of the foE calculations
	here->foE = max(pow(A*B*C*D, 0.25), pow(0.004*pow((1.0 + 0.021*phi), 2) , 0.25));
	
	return;
}

void SolarParameters(struct ControlPt *here, int month, double hour) {

	/*
	 
	 	SolarParameters() - Calculate the solar parmeters at the control point for the given 
	 		time and month.
	 
	 		INPUT
	 			struct ControlPt *here - The control point of interest
	 			int month - Month index
	 			double hour - Decimal hours
	  
	 		OUTPUT
	 			here->Sun.ha - Hour angle (radians)
	 			here->Sun.sha -  Sunrise/Sunset hour angle (radians)
	 			here->Sun.sza - Solar zenith angle (radians)
	  			here->Sun.decl - Solar declination (radians)
	  			here->Sun.eot- Equation of time (minutes)
	 			here->Sun.lsr - local sunrise (hours)
	 			here->Sun.lsn - local solar noon (hours)
	 			here->Sun.lss - local sunset (hours)

			SUBROUTINES
				None

		Thanks to the following references
		See www.analemma.com/Pages/framesPage.html
		See holbert.faculty.asu.edu/eee463/SolarCalcs.pdf
		Although W is + and E is - and the time zones are also reversed 
		See www.esrl.noaa.gov/gmd/grad/solcalc/solareqns.PDF
	 
	 */

	double cosphi;	// cosine of the solar zenith angle
	double tst;		// True solar time
	double toffset;
	double ltime;	// Local time 
	double tzone;	// Time zone
	double lambda;
	double epsilon;	
	double nu;
	double beta;
	double A = 0.98565327;		// Average angle per day
	double B = 3.98891967;		// Minutes pre degree of Earth's rotation
	double S = sin(23.45*D2R);	// Earth's tile sine
	double C = cos(23.45*D2R);	// Earth's tile cosine
	double V = 78.746118*D2R;		// Value of nu on March 21st

	int day;
	double D;

	// The day of the year (doty) array allows us to determine the day count of the day of interest
	int doty[12] = { 0, 31, 59, 90, 120, 152, 181, 212, 243, 273, 304, 334 }; 

	// Determine the local time, hours, minutes, seconds and time zone
	ltime = hour + (int)(here->L.lng/(15.0*D2R)); // Local time 
	tzone = (int)(here->L.lng/(15.0*D2R)); // hours
	
	// At present this code only works for the 15th day of the month
	// If this changes a day field should be added to the path structure
	// and passed into this routine
	day = 15;

	D = doty[month] + day + hour/24.0;

	// Calculate the Equation-of-Time
	// First find the time due to the elliptic orbit of the Earth
	// The average day is 360 degrees / 365.25 days a year assuming a circular orbit equals 0.985653
	// Assume that the perihelion ( The Earth is closest to the sun ) is on January 2nd.
	// So in D days of the year the earth moves through lambda degrees
	lambda = A*D2R*(D - 2);

	// Determine the arc length due to an elliptical orbit
	// ( 360 degrees / PI ) * 0.016713 the shape factor of the elliptic equals 1.915169
	nu = lambda + 1.915169*D2R*sin(lambda);

	// Find the angles associated with the tile of the Earth
	// epsilon is the mean sun angle of the Earth after N - 80 days
	epsilon = A*D2R*(D - 80);

	// epsilon is +- PI/2
	if(epsilon >= 270*D2R) {
		epsilon -= 2.0*PI;
	}
	else if(epsilon >= 90*D2R) {
		epsilon -= PI;
	}

    // The angle of the true sun is beta
	beta = atan(C*tan(epsilon));

	// Equation of Time = tilt effect + eclliptic effect
	// Where 0.398892 is the minutes per degree of Earth's rotation 
	// 1440 minutes per day /361 degrees per day 
	here->Sun.eot = B*((epsilon - beta) + (lambda - nu))*R2D;

	// Solar declination in radians
	here->Sun.decl =  asin(S*sin((sin(A*(D-2)*D2R)*0.016713 + A*(D-2)*D2R) - V));
	
	// Find the hour angle which can be found from the solar time corrected for the local longitude and the eot
	toffset = (((here->L.lng/(15.0*D2R)) - tzone)*60.0 + here->Sun.eot); // minutes

	tst = ltime*60 + toffset; // Apparent/Local/True solar time in minutes

	here->Sun.ha = ((tst/4.0) - 180)*D2R; // radians
	
	// Hour angle at sunrise and sunset in radians
	here->Sun.sha = acos((cos(90.833*(D2R))/(cos(here->L.lat)*cos(here->Sun.decl))) - (tan(here->L.lat)*tan(here->Sun.decl)));

	// The cosine of the solar zenith angle can be found
	cosphi = (sin(here->L.lat)*sin(here->Sun.decl)) + (cos(here->L.lat)*cos(here->Sun.decl)*cos(here->Sun.ha));

	 /* (watch out for the roundoff errors) */
    if ( fabs (cosphi) > 1.0 ) {
        if ( cosphi >= 0.0 )
            cosphi =  1.0;
        else
            cosphi = -1.0;
    }

	here->Sun.sza = acos(cosphi); // Solar zenith angle which will be positive even in the for southern latitudes

	// Switch the sign of the longitude for the time calculation
	// Local Sunrise relative to UTC in fractional hours
	here->Sun.lsr = (720.0 + (-here->L.lng - here->Sun.sha)*R2D*4.0 - here->Sun.eot)/60.0;
	
	// Local Sunset relative to UTC in fractional hours
	here->Sun.lss = (720.0 + (-here->L.lng + here->Sun.sha)*R2D*4.0 - here->Sun.eot)/60.0;

	// Local Solar noon relative to UTC in fractional hours
	here->Sun.lsn = (720.0 + (-here->L.lng)*R2D*4.0 - here->Sun.eot)/60.0;

	// Roll over the times. Note: add 24 because for the fmod(x, 24) x might be negative 
	here->Sun.lsr = fmod(here->Sun.lsr + 24.0, 24.0); 
	here->Sun.lss = fmod(here->Sun.lss + 24.0, 24.0);
	here->Sun.lsn = fmod(here->Sun.lsn + 24.0, 24.0);

	// Store the UTC time to here structure
	here->ltime = hour;

	return;

}

double BilinearInterpolation(double LL, double LR, double UL, double UR, double r, double c) {

	/*

	 BilinearInterpolation() - Interpolates a value given the Neighbors by 
			the method in ITU-R P.1144-5 (10/09)
	 
	 		INPUT	
	 			double LL - Lower left neighbor
	 			double LR - Lower right neighbor
	 			double UL - Upper left neighbor
	 			double UR - Upper right neighbor
	 			double r - Fraction row
	 			double c - Fractional column
	 
	 		OUTPUT
	 			returns the interpolated value

			SUBROUTINES
				None
	 
	 */
	
	return	LL*((1.0 - r)*(1.0 - c)) +
			UL*((r)*(1.0 - c)) +
			LR*((1.0 - r)*(c)) +
			UR*((r)*(c));

}


