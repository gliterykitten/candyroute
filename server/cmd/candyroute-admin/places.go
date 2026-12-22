// SPDX-License-Identifier: GPL-3.0-or-later
package main

import (
	"fmt"
	"math"
	"sort"
)

type place struct {
	name     string
	lat, lon float64
}

// The countries CandyRoute starts with. Others are added the same way, with
// --name and --at.
var launch = []struct {
	code, name string
	city       place
}{
	{"DE", "Germany", place{"Frankfurt", 50.11, 8.68}},
	{"NL", "Netherlands", place{"Amsterdam", 52.37, 4.90}},
	{"FR", "France", place{"Paris", 48.86, 2.35}},
	{"GB", "United Kingdom", place{"London", 51.51, -0.13}},
	{"PL", "Poland", place{"Warsaw", 52.23, 21.01}},
}

// Data centres whose place is public knowledge; the server measures how far
// away they are.
var references = map[string]place{
	"eu-central-1": {"Frankfurt", 50.11, 8.68}, "eu-west-1": {"Dublin", 53.35, -6.26}, "eu-west-2": {"London", 51.51, -0.13}, "eu-west-3": {"Paris", 48.86, 2.35},
	"eu-north-1": {"Stockholm", 59.33, 18.07}, "eu-south-1": {"Milan", 45.46, 9.19}, "eu-south-2": {"Zaragoza", 41.65, -0.89}, "eu-central-2": {"Zurich", 47.38, 8.54},
	"us-east-1": {"Virginia", 39.04, -77.49}, "us-east-2": {"Ohio", 39.96, -83.00}, "us-west-1": {"San Francisco", 37.77, -122.42}, "us-west-2": {"Oregon", 45.84, -119.70},
	"ca-central-1": {"Montreal", 45.50, -73.57}, "sa-east-1": {"Sao Paulo", -23.55, -46.63}, "me-south-1": {"Bahrain", 26.07, 50.55}, "me-central-1": {"Dubai", 25.20, 55.27},
	"af-south-1": {"Cape Town", -33.92, 18.42}, "ap-south-1": {"Mumbai", 19.08, 72.88}, "ap-southeast-1": {"Singapore", 1.35, 103.82}, "ap-southeast-2": {"Sydney", -33.87, 151.21},
	"ap-northeast-1": {"Tokyo", 35.68, 139.69}, "ap-northeast-2": {"Seoul", 37.57, 126.98},
}

func km(a, b place) float64 {
	r := math.Pi / 180
	h := math.Pow(math.Sin((b.lat-a.lat)*r/2), 2) + math.Cos(a.lat*r)*math.Cos(b.lat*r)*math.Pow(math.Sin((b.lon-a.lon)*r/2), 2)
	return 2 * 6371 * math.Asin(math.Sqrt(h))
}

// locate judges a claimed place by round-trip times. Light in glass covers at
// most 100 km per millisecond there and back, so an answer that comes too
// quickly proves the claim wrong. It can't prove a claim right: what is left
// is "the times fit".
func locate(claim place, ms map[string]float64) (evidence, problem string) {
	type ref struct {
		place
		km, ms float64
	}
	var all []ref
	for id, t := range ms {
		if p, ok := references[id]; ok && t > 0 {
			all = append(all, ref{p, km(claim, p), t})
		}
	}
	if len(all) < 3 {
		return "", "too few reference places answered to judge the location"
	}
	sort.Slice(all, func(i, k int) bool { return all[i].ms < all[k].ms })
	evidence = fmt.Sprintf("%.1f ms from %s", all[0].ms, all[0].name)
	for _, r := range all {
		if r.km > r.ms*100+30 {
			return evidence, fmt.Sprintf("it can't be in %s: %s is %.0f km from there, but answers in %.1f ms", claim.name, r.name, r.km, r.ms)
		}
	}
	near := all[0]
	for _, r := range all {
		if r.km < near.km {
			near = r
		}
	}
	if limit := near.km/100*2.5 + 8; near.ms > limit {
		return evidence, fmt.Sprintf("it doesn't seem to be in %s: %s should answer within %.0f ms, and took %.1f ms", claim.name, near.name, limit, near.ms)
	}
	return evidence, ""
}
